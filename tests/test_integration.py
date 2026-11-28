"""End-to-end checks on real simulator runs. Run with: tools/gate.sh, or
.venv/bin/python -m unittest discover -s tests -v after sourcing .env."""
import os
import shutil
import subprocess
import tempfile
import unittest

import pandas as pd

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build", "optimized")
HIGHWAY = os.path.join(BUILD, "scratch", "HIGHWAY")
URBAN = os.path.join(BUILD, "scratch", "URBAN")
SUMO_CFG = os.path.join(ROOT, "scenarios", "sumo", "highway_2km", "highway.sumocfg")
TIMEOUT = 600

SSPS_COLUMNS = ["node", "time", "frame", "subframe", "iterations", "rsrpThreshold", "nCSRfinal",
                "nCSRpastTx", "nCSRinitial", "Cresel", "RRI", "RRIslots", "PDB", "txPerTB",
                "grantIndex", "trigger", "nextFrame", "nextSubframe", "rbStart", "rbLen",
                "reEvalEnabled", "reEvalFrame", "reEvalSubframe", "priority"]
RX_COLUMNS = ["rxTime", "packetID", "distance", "txID", "rxID", "decoded", "lossType", "txIndex",
              "trigger", "announced", "latency"]
TX_COLUMNS = ["node", "packet", "genTime", "txIndex", "txTime", "frame", "subframe", "Cresel", "RRI",
              "psschRbStart", "psschRbLen", "psschRbLenTb", "pscchRbStart", "pscchRbLen"]
RESERVATION_COLUMNS = ["node", "time", "unusedSubchannelRatio", "unusedReservations", "reservations",
                       "latencyReselections", "sizeReselections", "counterReselections", "transmissions"]
POS_COLUMNS = ["time", "node", "x", "y", "z", "vx", "vy", "vz", "traffic", "inside"]


def run_highway(*arguments, cwd=None, program=HIGHWAY):
    """Runs HIGHWAY (or URBAN) in a scratch directory and returns (output folder, stdout)."""
    workdir = cwd or tempfile.mkdtemp(prefix="morev2x-test-")
    env = dict(os.environ, DYLD_LIBRARY_PATH=BUILD)
    done = subprocess.run([program] + list(arguments), cwd=workdir, env=env, timeout=TIMEOUT,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if done.returncode != 0:
        raise AssertionError("%s %s failed with %d:\n%s"
                             % (os.path.basename(program), " ".join(arguments), done.returncode,
                                done.stdout[-3000:]))
    results = os.path.join(workdir, "results")
    folders = sorted(os.listdir(results))
    return os.path.join(results, folders[-1]), done.stdout


def read(folder, name, columns):
    return pd.read_csv(os.path.join(folder, name), header=None, names=columns)


class ScratchRuns(unittest.TestCase):
    def tearDown(self):
        for path in getattr(self, "scratch", []):
            shutil.rmtree(path, ignore_errors=True)

    def highway(self, *arguments, program=HIGHWAY):
        workdir = tempfile.mkdtemp(prefix="morev2x-test-")
        self.scratch = getattr(self, "scratch", []) + [workdir]
        return run_highway(*arguments, cwd=workdir, program=program)

    def urban(self, *arguments):
        return self.highway(*arguments, program=URBAN)


class BaselineHighway(ScratchRuns):
    def test_v2x_tag_reaches_the_mac(self):
        # Without the weak UdpClient::Send the tag is missing and PDB is uninitialised memory
        folder, _ = self.highway("--Vehicles=20", "--simTime=3", "--Periodic", "--mcs=13")
        ssps = read(folder, "SSPSlog.txt", SSPS_COLUMNS)
        self.assertGreater(len(ssps), 0)
        self.assertTrue(ssps.PDB.isin([20, 100]).all(), ssps.PDB.unique())
        self.assertTrue(ssps.RRI.isin([20, 100]).all(), ssps.RRI.unique())

    def test_candidate_lists_shrink_in_order(self):
        folder, _ = self.highway("--Vehicles=40", "--simTime=3", "--Periodic", "--mcs=13")
        ssps = read(folder, "SSPSlog.txt", SSPS_COLUMNS)
        self.assertTrue((ssps.nCSRfinal <= ssps.nCSRpastTx).all())
        self.assertTrue((ssps.nCSRpastTx <= ssps.nCSRinitial).all())
        self.assertTrue((ssps.nCSRfinal >= 0.2 * ssps.nCSRpastTx).all(), "the 20 % rule of step 1")

    def test_reception_log_is_consistent(self):
        folder, _ = self.highway("--Vehicles=40", "--simTime=3", "--Periodic", "--mcs=13")
        rx = read(folder, "ReceivedLog.txt", RX_COLUMNS)
        self.assertTrue((rx[rx.decoded == 1].lossType == 9).all())
        self.assertTrue(rx[rx.decoded == 0].lossType.isin([0, 1, 2, 3]).all())
        close = rx[rx.distance < 100]
        self.assertGreater(close.decoded.mean(), 0.7, "PDR below 100 m")
        far = rx[rx.distance > 2000]
        self.assertLess(far.decoded.mean(), close.decoded.mean() / 2, "PDR must fall with distance")

    def test_same_seed_is_reproducible(self):
        first, _ = self.highway("--Vehicles=20", "--simTime=2", "--Periodic", "--mcs=13", "--seed=5")
        second, _ = self.highway("--Vehicles=20", "--simTime=2", "--Periodic", "--mcs=13", "--seed=5")
        third, _ = self.highway("--Vehicles=20", "--simTime=2", "--Periodic", "--mcs=13", "--seed=6")
        def ssps(folder):
            with open(os.path.join(folder, "SSPSlog.txt")) as log:
                return log.read()
        self.assertEqual(ssps(first), ssps(second))
        self.assertNotEqual(ssps(first), ssps(third))


class TrafficAndSchedulerModes(ScratchRuns):
    """Every mode the scenario exposes has to reach the end of a short run."""
    MODES = {
        "periodic": ["--Periodic"],
        "aperiodic": ["--Aperiodic"],
        "mixed": ["--Mixed", "--Percentage=50"],
        "adaptive": ["--Mixed", "--Percentage=50", "--Adaptive"],
        "dynamic": ["--Periodic", "--Dynamic"],
        "retx": ["--Periodic", "--ReTx"],
        "reevaluation": ["--Periodic", "--ReEvaluation"],
        "allslots": ["--Periodic", "--ReEvaluation", "--AllSlots"],
        "umh": ["--Periodic", "--ReTx", "--ReEvaluation", "--UMH"],
        "variablesize": ["--Aperiodic", "--VariableSize"],
        "numerology1": ["--Periodic", "--Numerology=1", "--SubChannel=10"],
        "numerology2": ["--Periodic", "--Numerology=2", "--SubChannel=10", "--ChannelBW=20"],
        "freqreuse": ["--Periodic", "--Dynamic", "--FreqReuse", "--ReuseDist=500"],
        "avgrri": ["--Aperiodic", "--AvgRRI"],
        "aperiodic_reeval": ["--Aperiodic", "--ReTx", "--ReEvaluation"],
        "adaptive_rri": ["--Periodic", "--AdaptiveRRI"],
        "adaptive_rri_retx": ["--Periodic", "--AdaptiveRRI", "--ReTx", "--ReEvaluation"],
        "adaptive_rri_aperiodic": ["--Aperiodic", "--AdaptiveRRI"],
        "adaptive_rri_mixed": ["--Mixed", "--Percentage=50", "--AdaptiveRRI"],
    }

    def test_all_modes(self):
        for name, flags in self.MODES.items():
            with self.subTest(mode=name):
                folder, _ = self.highway("--Vehicles=15", "--simTime=3", "--mcs=13", *flags)
                self.assertGreater(os.path.getsize(os.path.join(folder, "SSPSlog.txt")), 0)
                self.assertGreater(os.path.getsize(os.path.join(folder, "ReceivedLog.txt")), 0)


class PerNodeSchedulers(ScratchRuns):
    def test_even_ues_keep_sps_by_default(self):
        folder, _ = self.highway("--Vehicles=20", "--simTime=4", "--Periodic", "--mcs=13")
        ssps = read(folder, "SSPSlog.txt", SSPS_COLUMNS)
        even = ssps[(ssps.node % 2 == 0) & (ssps.RRI == 100)]
        self.assertTrue((even.Cresel >= 5).all(), even.Cresel.unique())

    def test_legacy_flag_restores_the_upstream_behaviour(self):
        folder, _ = self.highway("--Vehicles=20", "--simTime=4", "--Periodic", "--mcs=13",
                                 "--LegacyEvenUeOneShot=true")
        ssps = read(folder, "SSPSlog.txt", SSPS_COLUMNS)
        self.assertTrue((ssps[ssps.node % 2 == 0].Cresel == 1).all())

    def test_sps_and_dynamic_coexist(self):
        folder, _ = self.highway("--Vehicles=20", "--simTime=5", "--Periodic", "--mcs=13",
                                 "--SchedulerMap=1-10:sps;11-20:dynamic")
        ssps = read(folder, "SSPSlog.txt", SSPS_COLUMNS)
        sps = ssps[ssps.node <= 10]
        dynamic = ssps[ssps.node > 10]
        self.assertTrue((sps.Cresel >= 5).all(), "SPS UEs must keep multi-period grants")
        self.assertTrue((dynamic.Cresel == 1).all(), "dynamic UEs must reselect for every packet")
        self.assertGreater(len(dynamic) / dynamic.node.nunique(), 3 * len(sps) / sps.node.nunique())

    def test_rsrp_mcs_and_retx_are_per_node(self):
        folder, _ = self.highway("--Vehicles=30", "--simTime=4", "--Periodic", "--mcs=13",
                                 "--SchedulerMap=1-10:rsrp=-126;11-20:mcs=5;21-30:retx")
        ssps = read(folder, "SSPSlog.txt", SSPS_COLUMNS)
        tx = read(folder, "phyDebugShort.txt", TX_COLUMNS)
        low = ssps[ssps.node <= 10].rsrpThreshold.min()
        rest = ssps[ssps.node > 10].rsrpThreshold.min()
        self.assertEqual(low, -126)
        self.assertEqual(rest, -128)
        self.assertGreater(tx[(tx.node > 10) & (tx.node <= 20)].psschRbLen.mean(),
                           tx[tx.node <= 10].psschRbLen.mean(), "a lower MCS needs more RBs")
        self.assertTrue((ssps[ssps.node > 20].txPerTB == 2).all())
        self.assertTrue((ssps[ssps.node <= 20].txPerTB == 1).all())

    def test_map_file_records_what_was_applied(self):
        folder, _ = self.highway("--Vehicles=4", "--simTime=1", "--Periodic", "--mcs=13",
                                 "--SchedulerMap=2-3:dynamic+retx+rsrp=-110")
        applied = pd.read_csv(os.path.join(folder, "SchedulerMap.txt"), header=None,
                              names=["node", "dynamic", "retx", "reeval", "rsrp", "mcs", "pkeep", "adaptive",
                                     "priority", "preemption"]).set_index("node")
        self.assertEqual(applied.dynamic.tolist(), [0, 1, 1, 0])
        self.assertEqual(applied.retx.tolist(), [0, 1, 1, 0])
        self.assertEqual(applied.rsrp.tolist(), [-128, -110, -110, -128])

    def counter_reselections(self, *flags):
        # SSPSlog.txt is only flushed by a later selection, so it can stay empty here
        folder, _ = self.highway("--Vehicles=12", "--simTime=8", "--Periodic", "--mcs=13", *flags)
        log = read(folder, "ReservationsLog.txt", RESERVATION_COLUMNS)
        return log.groupby("node").counterReselections.sum()

    def test_pkeep_holds_grants_past_the_counter(self):
        selections = self.counter_reselections("--pkeep=1")
        self.assertEqual(selections.max(), 1, "one selection, then the grant is kept")
        self.assertGreater(self.counter_reselections("--pkeep=0").mean(), 1)

    def test_pkeep_is_per_node(self):
        selections = self.counter_reselections("--SchedulerMap=1-6:pkeep=1;7-12:pkeep=0")
        self.assertEqual(selections[selections.index <= 6].max(), 1)
        self.assertGreater(selections[selections.index > 6].mean(), 1)

    def test_unknown_option_is_refused(self):
        with self.assertRaises(AssertionError):
            self.highway("--Vehicles=4", "--simTime=1", "--Periodic", "--mcs=13",
                         "--SchedulerMap=1-2:nonsense")


class SumoMobility(ScratchRuns):
    def sumo_run(self, *extra):
        return self.highway("--simTime=8", "--Periodic", "--mcs=13", "--PosLog=true",
                            "--sumoCfg=" + SUMO_CFG, *extra)

    def test_live_vehicles_follow_the_road(self):
        folder, out = self.sumo_run("--Vehicles=80", "--sumoWarmup=60")
        self.assertIn("vehicles without a node 0", out)
        positions = read(folder, "posFile.txt", POS_COLUMNS)
        active = positions[positions.y > -5e4]
        self.assertGreater(active.node.nunique(), 30)
        # a departed vehicle coasts for SumoMobilityConfig::parkDelay past the end of the road
        self.assertTrue(active.x.between(-10, 2010).all())
        self.assertTrue(active.y.abs().lt(20).all())
        moved = active.sort_values(["node", "time"]).groupby("node").x
        step = (moved.diff().abs() / 0.1).dropna()
        self.assertTrue(step.between(5, 45).mean() > 0.95, "vehicles should move at road speed")

    def test_parked_nodes_stay_silent(self):
        folder, _ = self.sumo_run("--Vehicles=80", "--sumoWarmup=60")
        positions = read(folder, "posFile.txt", POS_COLUMNS)
        tx = read(folder, "phyDebugShort.txt", TX_COLUMNS)
        always_parked = set(positions.node) - set(positions[positions.y > -5e4].node)
        self.assertGreater(len(always_parked), 0, "the pool should be larger than the traffic")
        self.assertFalse(always_parked & set(tx.node))

    def test_logs_survive_sumo_coordinates(self):
        folder, _ = self.sumo_run("--Vehicles=80", "--sumoWarmup=60")
        self.assertGreater(os.path.getsize(os.path.join(folder, "CBR_OutputFile.txt")), 0)
        rx = read(folder, "ReceivedLog.txt", RX_COLUMNS)
        self.assertGreater(rx[rx.distance < 100].decoded.mean(), 0.5)
        self.assertLess(rx.distance.max(), 5000, "a parked node reached the reception log")

    def test_small_pool_rejects_vehicles_without_crashing(self):
        _, out = self.sumo_run("--Vehicles=5", "--sumoWarmup=60")
        self.assertRegex(out, r"Peak active vehicles 5, vehicles without a node [1-9]")

    def test_nodes_are_recycled_when_vehicles_leave(self):
        _, out = self.highway("--simTime=40", "--Periodic", "--mcs=13", "--Vehicles=75",
                              "--sumoCfg=" + SUMO_CFG, "--sumoWarmup=60")
        self.assertIn("vehicles without a node 0", out)

    def test_no_sumo_process_survives(self):
        self.sumo_run("--Vehicles=20", "--sumoWarmup=10")
        running = subprocess.run(["pgrep", "-f", "highway.sumocfg"], stdout=subprocess.PIPE, text=True)
        self.assertEqual(running.stdout.strip(), "")

    def test_trace_replay_matches_the_recording(self):
        workdir = tempfile.mkdtemp(prefix="morev2x-trace-")
        self.scratch = getattr(self, "scratch", []) + [workdir]
        fcd = os.path.join(workdir, "fcd.xml")
        trace = os.path.join(workdir, "trace.csv")
        subprocess.check_call([os.path.join(os.environ["SUMO_HOME"], "bin", "sumo"), "-c", SUMO_CFG,
                               "--end", "75", "--fcd-output", fcd], stdout=subprocess.DEVNULL,
                              stderr=subprocess.DEVNULL)
        subprocess.check_call([os.path.join(ROOT, ".venv", "bin", "python"),
                               os.path.join(ROOT, "tools", "fcd2trace.py"), fcd, trace,
                               "--begin", "60", "--end", "75"], stdout=subprocess.DEVNULL)
        recorded = pd.read_csv(trace)
        folder, out = self.highway("--simTime=8", "--Periodic", "--mcs=13", "--PosLog=true",
                                   "--Vehicles=%d" % (recorded.node_id.max() + 1),
                                   "--mobilityTrace=" + trace)
        self.assertIn("vehicles without a node 0", out)
        positions = read(folder, "posFile.txt", POS_COLUMNS)
        sample = positions[(positions.time == 5.0) & (positions.y > -5e4)]
        expected = recorded[recorded.time == 5.0]
        self.assertEqual(len(sample), len(expected))
        merged = sample.assign(node_id=sample.node - 1).merge(expected, on="node_id")
        self.assertLess((merged.x_x - merged.x_y).abs().max(), 0.5)
        tx = read(folder, "phyDebugShort.txt", TX_COLUMNS)
        self.assertGreater(len(tx), 0)


class PriorityAndPreemption(ScratchRuns):
    REEVAL_COLUMNS = ["freshGrant", "node", "time", "packet", "checkedTxIndex", "frame", "subframe", "lastFrame",
                      "lastSubframe", "csr", "checkFrame", "checkSubframe", "reselected", "kind", "priority"]

    def run_mixed(self, *extra):
        # 40 UEs at 20 ms RRI on a 10 MHz channel: busy enough for reservations to overlap
        return self.highway("--Vehicles=40", "--simTime=6", "--Periodic", "--mcs=13", "--PDB=20", "--ReEvaluation",
                            "--SchedulerMap=1-20:prio=2+preempt;21-40:prio=6+preempt", *extra)

    def test_only_lower_priorities_are_preempted(self):
        folder, _ = self.run_mixed()
        log = read(folder, "ReEvaluationsLog.txt", self.REEVAL_COLUMNS)
        checks = log[log.kind == 1]
        self.assertGreater(len(checks), 0, "announced resources are checked")
        preempted = checks[checks.reselected == 1]
        self.assertGreater(len(preempted), 0, "some priority 6 resources are taken by priority 2")
        self.assertEqual(set(preempted.priority), {6})
        self.assertTrue((preempted.node > 20).all())
        ssps = read(folder, "SSPSlog.txt", SSPS_COLUMNS)
        self.assertIn(5, set(ssps.trigger), "pre-emptions appear as trigger 5")
        self.assertEqual(set(ssps[ssps.trigger == 5].priority), {6})

    def test_priority_reaches_the_sci_and_the_log(self):
        folder, _ = self.highway("--Vehicles=10", "--simTime=3", "--Periodic", "--mcs=13",
                                 "--SchedulerMap=1-5:prio=3;6-10:prio=7")
        ssps = read(folder, "SSPSlog.txt", SSPS_COLUMNS)
        self.assertEqual(set(ssps[ssps.node <= 5].priority), {3})
        self.assertEqual(set(ssps[ssps.node > 5].priority), {7})

    def test_no_preemption_without_the_flag(self):
        folder, _ = self.highway("--Vehicles=20", "--simTime=4", "--Periodic", "--mcs=13", "--PDB=20",
                                 "--ReEvaluation", "--SchedulerMap=1-10:prio=2;11-20:prio=6")
        log = read(folder, "ReEvaluationsLog.txt", self.REEVAL_COLUMNS)
        self.assertEqual((log.kind == 1).sum(), 0)


class TransmissionsPerTb(ScratchRuns):
    def test_three_transmissions_within_32_slots(self):
        folder, _ = self.highway("--Vehicles=20", "--simTime=4", "--Periodic", "--mcs=13", "--ReEvaluation",
                                 "--SchedulerMap=1-10:tx=3;11-20:tx=2")
        ssps = read(folder, "SSPSlog.txt", SSPS_COLUMNS)
        self.assertEqual(set(ssps[ssps.node <= 10].txPerTB), {3})
        self.assertEqual(set(ssps[ssps.node > 10].txPerTB), {2})
        tx = read(folder, "phyDebugShort.txt", TX_COLUMNS)
        copies = tx[tx.node <= 10].groupby("packet")
        self.assertEqual(copies.txIndex.max().max(), 3)
        self.assertTrue((copies.txTime.nunique() == copies.size()).all(), "one slot per transmission")
        span = copies.txTime.max() - copies.txTime.min()
        self.assertLess(span.max(), 0.032 + 1e-9, "the transmissions of a TB fit in 32 slots")

    def test_extra_copies_are_decoded(self):
        folder, _ = self.highway("--Vehicles=20", "--simTime=4", "--Periodic", "--mcs=13", "--SchedulerMap=1-20:tx=3")
        rx = read(folder, "ReceivedLog.txt", RX_COLUMNS)
        self.assertEqual(set(rx.txIndex), {1, 2, 3})
        self.assertGreater(rx[(rx.txIndex == 3) & (rx.distance < 200)].decoded.mean(), 0.8)


class MultipleFlows(ScratchRuns):
    DROP_COLUMNS = ["node", "time", "packet", "genTime", "pdb", "bytes", "reason"]

    def two_flows(self, *extra):
        # CAM-like traffic at priority 5 and a 20 ms platoon-like class at priority 2 on every UE
        return self.highway("--Vehicles=30", "--simTime=4", "--Periodic", "--mcs=13", "--SchedulerMap=1-30:prio=5",
                            "--ExtraFlow=20:20:150:2:sps", *extra)

    def test_each_flow_has_its_own_process(self):
        folder, _ = self.two_flows()
        ssps = read(folder, "SSPSlog.txt", SSPS_COLUMNS)
        self.assertEqual(set(ssps.groupby("node").priority.nunique()), {2}, "every UE selects for both classes")
        rri = ssps.groupby("priority").RRI.unique()
        self.assertEqual(list(rri[2]), [20])

    def test_one_pssch_per_slot(self):
        folder, _ = self.two_flows()
        tx = read(folder, "phyDebugShort.txt", TX_COLUMNS)
        self.assertEqual(tx.groupby(["node", "txTime"]).size().max(), 1)
        path = os.path.join(folder, "MacDropLog.txt")
        drops = read(folder, "MacDropLog.txt", self.DROP_COLUMNS) if os.path.exists(path) else pd.DataFrame()
        conflicts = (drops.reason == "intra-ue-conflict").sum() if len(drops) else 0
        self.assertLess(conflicts, 0.01 * len(tx), "sibling flows avoid each other's slots")

    def test_dynamic_extra_flow(self):
        folder, _ = self.two_flows("--ExtraFlow=50:50:150:3:dynamic")
        ssps = read(folder, "SSPSlog.txt", SSPS_COLUMNS)
        self.assertTrue((ssps[ssps.priority == 3].Cresel <= 1).all(), "a new selection for every packet")

    def test_single_flow_is_unchanged(self):
        # Without --ExtraFlow there is one pool, and the selection order cannot change
        folder, _ = self.highway("--Vehicles=20", "--simTime=3", "--Periodic", "--mcs=13")
        self.assertFalse(os.path.exists(os.path.join(folder, "MacDropLog.txt")))


class UnservablePackets(ScratchRuns):
    DROP_COLUMNS = ["node", "time", "packet", "genTime", "pdb", "bytes", "reason"]

    def test_packets_too_large_for_the_channel_are_dropped(self):
        # 10 MHz at 60 kHz is 11 RBs, one subchannel: no 300 B packet fits. This used to
        # re-select in every slot until re-evaluation aborted on an empty window.
        folder, _ = self.highway("--Vehicles=20", "--simTime=2", "--Periodic", "--mcs=13",
                                 "--Numerology=2", "--ChannelBW=10", "--ReEvaluation")
        drops = read(folder, "MacDropLog.txt", self.DROP_COLUMNS)
        self.assertGreater(len(drops), 0)
        self.assertEqual(set(drops.reason), {"oversize"})

    def test_mu2_at_20_mhz_delivers(self):
        folder, _ = self.highway("--Vehicles=20", "--simTime=2", "--Periodic", "--mcs=14",
                                 "--Numerology=2", "--ChannelBW=20", "--SubChannel=12", "--ReEvaluation")
        self.assertFalse(os.path.exists(os.path.join(folder, "MacDropLog.txt")))
        rx = read(folder, "ReceivedLog.txt", RX_COLUMNS)
        self.assertGreater(rx[rx.distance < 200].decoded.mean(), 0.9)


class Urban(ScratchRuns):
    COMMON = ["--Vehicles=40", "--simTime=3", "--Periodic", "--mcs=13", "--seed=2"]

    def test_the_blocks_cut_the_links_between_streets(self):
        # The same drop with the blocks and with an open grid (a buildings file with no rows)
        empty = os.path.join(tempfile.mkdtemp(prefix="morev2x-open-"), "open.csv")
        self.scratch = getattr(self, "scratch", []) + [os.path.dirname(empty)]
        with open(empty, "w") as out:
            out.write("building,corners\n")
        open_folder, _ = self.urban(*self.COMMON, "--Buildings=" + empty)
        grid_folder, _ = self.urban(*self.COMMON)
        def far(folder):
            # 400-600 m: UMi LOS is about -75 dBm there, NLOS below the -103.5 dBm sensitivity
            rx = read(folder, "ReceivedLog.txt", RX_COLUMNS)
            rx = rx[(rx.distance > 400) & (rx.distance < 600)]
            self.assertGreater(len(rx), 100)
            return (rx.lossType == 0).mean()
        self.assertGreater(far(grid_folder), far(open_folder) + 0.2, "links across a block fall below sensitivity")

    def test_one_building_per_block(self):
        folder, _ = self.urban("--Vehicles=10", "--simTime=1", "--Periodic", "--mcs=13", "--GridX=2", "--GridY=3")
        blocks = pd.read_csv(os.path.join(folder, "buildings.csv"))
        self.assertEqual(len(blocks), 6)
        corners = [[float(v) for v in row.split()] for row in blocks.corners]
        xs = sorted({c[0] for c in corners} | {c[2] for c in corners})
        ys = sorted({c[1] for c in corners} | {c[5] for c in corners})
        self.assertEqual(xs, [10, 423, 443, 856])           # 413 m buildings, 20 m streets
        self.assertEqual(ys, [10, 240, 260, 490, 510, 740])  # 230 m buildings

    def test_vehicles_stay_on_the_lanes(self):
        # One block, 200 km/h for 3 s: every vehicle crosses the grid edge at least once
        folder, _ = self.urban("--Vehicles=20", "--simTime=3", "--Periodic", "--mcs=13", "--GridX=1",
                               "--GridY=1", "--Speed=200", "--PosLog=true")
        pos = read(folder, "posFile.txt", POS_COLUMNS)
        lanes = [-5.25, -1.75, 1.75, 5.25]
        on_x = pos.y.round(2).isin(lanes)   # streets along x at y = 0
        on_y = pos.x.round(2).isin(lanes)   # streets along y at x = 0
        self.assertTrue((on_x | on_y).all())
        # The wrap runs every 100 ms, so a vehicle is at most 5.6 m past the edge
        self.assertTrue(pos[on_x].x.between(-6, 439).all(), pos[on_x].x.describe())
        self.assertTrue(pos[on_y].y.between(-6, 256).all(), pos[on_y].y.describe())
        self.assertGreater(pos.groupby("node").x.agg(lambda x: x.diff().abs().max()).max(), 400, "a vehicle wrapped")

    def test_highway_has_no_urban_option(self):
        with self.assertRaises(AssertionError):
            self.highway("--Vehicles=10", "--simTime=1", "--Periodic", "--UrbanChannel=true")


class AdaptiveReservation(ScratchRuns):
    def test_rri_stays_on_the_grid(self):
        folder, _ = self.highway("--Vehicles=40", "--simTime=6", "--Periodic", "--mcs=13", "--AdaptiveRRI")
        rri = read(folder, "SSPSlog.txt", SSPS_COLUMNS).RRI
        self.assertTrue(rri.between(20, 100).all(), rri.unique())
        self.assertTrue((rri % 10 == 0).all(), rri.unique())

    def test_packet_period_follows_the_rri(self):
        folder, _ = self.highway("--Vehicles=20", "--simTime=8", "--Periodic", "--mcs=13", "--AdaptiveRRI")
        tx = read(folder, "phyDebugShort.txt", TX_COLUMNS).sort_values(["node", "genTime"])
        tx["period"] = tx.groupby("node").genTime.diff() * 1000
        # The packet after an RRI change was already scheduled with the old period
        unchanged = (tx.groupby("node").RRI.diff() == 0) & (tx.groupby("node").RRI.diff(2) == 0)
        steady = tx[tx.period.notna() & unchanged]
        self.assertGreater(len(steady), 50)
        self.assertLess((steady.period - steady.RRI).abs().max(), 0.5, "the traffic drifted from the grant")

    def test_it_is_per_node(self):
        folder, _ = self.highway("--Vehicles=20", "--simTime=6", "--Periodic", "--mcs=13",
                                 "--SchedulerMap=1-10:adaptive")
        ssps = read(folder, "SSPSlog.txt", SSPS_COLUMNS)
        self.assertTrue(ssps[ssps.node > 10].RRI.isin([20, 100]).all(), "other nodes keep their RRI")
        self.assertTrue(set(ssps[ssps.node <= 10].RRI) - {20, 100}, "adaptive nodes should leave the fixed RRIs")

    def test_off_by_default(self):
        folder, _ = self.highway("--Vehicles=10", "--simTime=3", "--Periodic", "--mcs=13")
        applied = pd.read_csv(os.path.join(folder, "SchedulerMap.txt"), header=None).iloc[:, -1]
        self.assertTrue((applied == 0).all())


class ParameterSweep(ScratchRuns):
    def test_sweep_runs_every_combination_and_resumes(self):
        workdir = tempfile.mkdtemp(prefix="morev2x-sweep-")
        self.scratch = [workdir]
        config = os.path.join(workdir, "sweep.yaml")
        with open(config, "w") as out:
            out.write("simTime: 3\nmcs: 13\nPeriodic: true\nseed: 1\nVehicles: [4, 6]\nRSRP: [-128, -118]\n")
        output = os.path.join(workdir, "out")
        command = [os.path.join(ROOT, ".venv", "bin", "python"), os.path.join(ROOT, "tools", "run_sweep.py"),
                   config, "--jobs", "2", "--output", output]
        subprocess.run(command, check=True, stdout=subprocess.DEVNULL)
        summary = pd.read_csv(os.path.join(output, "summary.csv"))
        self.assertEqual(sorted(zip(summary.Vehicles, summary.RSRP)),
                         sorted([(4, -128), (4, -118), (6, -128), (6, -118)]))
        self.assertFalse(summary.failed.any())
        self.assertGreater(summary.transmissions.min(), 0)

        marker = os.path.join(output, "Vehicles4_RSRP-128", "stdout.log")
        stamp = os.path.getmtime(marker)
        subprocess.run(command, check=True, stdout=subprocess.DEVNULL)
        self.assertEqual(os.path.getmtime(marker), stamp, "a finished run must not start again")


class Fingerprint(unittest.TestCase):
    """T-FP-1 (docs/designs/etsi-facilities.md N2): HIGHWAY, URBAN and the fixed QOS smoke run
    give the hashes recorded on develop 77ab3a1 in tests/baselines/fingerprint.txt. A change
    meant to alter default behaviour updates that file in the same commit, and says so."""

    def test_default_runs_match_the_recorded_fingerprints(self):
        done = subprocess.run([os.path.join(ROOT, "tools", "fingerprint.sh")], cwd=ROOT, timeout=TIMEOUT,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        self.assertEqual(done.returncode, 0, done.stdout[-3000:])
        expected = open(os.path.join(ROOT, "tests", "baselines", "fingerprint.txt")).read().split()
        self.assertEqual(done.stdout.split(), expected)


if __name__ == "__main__":
    unittest.main()
