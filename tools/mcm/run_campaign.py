#!/usr/bin/env python3
"""Multi-seed replay campaign for the smart-intersection MCM study.

Stage A  SUMO seeds -> MCM trace folders (resumable per seed)
Stage B  trace replays under the compared scheduler configs (resumable per run)
Stage C  per-run metrics: session_metrics.py + tools/qos/metrics.py

Configs (all --Urban=1, paired ns-3 seed = SUMO seed):
  base     plain Mode 2
  allsps   SB-SPS everywhere + reevaluation + preemption + priority-aware sensing
  persps   SB-SPS for cam/intent/execution, dynamic for the negotiation classes
  rcs      Repeated Contention Scheduling, uniform PMF
  rcsrel   RCS + priority-aware PMF: fully skewed on round 1, relaxing smoothly
           to uniform on the last round (NrV2XRcsContention::RoundRelax)

Resumable: every replay is skipped when its .done marker exists.

  .venv/bin/python tools/mcm/run_campaign.py                    # full campaign
  .venv/bin/python tools/mcm/run_campaign.py --seeds 1,2        # seed subset
  .venv/bin/python tools/mcm/run_campaign.py --configs rcsrel   # config subset
  .venv/bin/python tools/mcm/run_campaign.py --status           # progress table

Saturation campaign (higher density, tighter pool):
  .venv/bin/python tools/mcm/run_campaign.py --density 0.6 \\
      --channel-bw 10 --subchannel 12 --out-root results/camp_d0.6_bw10
"""

import argparse
import csv
import os
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MCS = "/Users/hadih/Documents/MCS-Smart-Intersection"
SUMO_HOME = "/Users/hadih/Documents/groupcast-adaptation-ns3/sumo"
BIN = os.path.join(ROOT, "build/optimized/scratch/MCM")
OUT = os.path.join(ROOT, "results/camp")
RESOURCE_FLAGS = []          # e.g. ["--ChannelBW=10", "--SubChannel=12"]


def check_binary_library_consistency():
    """Refuse to run when the binary's ns-3 libraries resolve elsewhere.

    .env exports DYLD_LIBRARY_PATH=$MOREV2X_BUILD, and dyld resolves that
    directory before the binary's absolute install names. A stale library in
    that directory silently shadows every freshly built binary (see
    docs/known-issues/queue-mode-heap-corruption.md). Comparing the directory
    each linked ns-3 library actually lives in with the binary's own directory
    catches the mismatch before hours of results are produced against old code.
    """
    out = subprocess.run(["otool", "-L", BIN], capture_output=True, text=True, check=True).stdout
    bindir = os.path.dirname(os.path.dirname(BIN))  # build/optimized
    shadowed = []
    for line in out.splitlines()[1:]:
        path = line.strip().split(" (compatibility")[0].strip()
        if "libns3.22-" in path and not path.startswith(bindir):
            shadowed.append(path)
    if shadowed:
        raise SystemExit(
            "run_campaign: %s links ns-3 libraries outside %s:\n  %s\n"
            "DYLD_LIBRARY_PATH (set by .env) will shadow them with a possibly "
            "stale library. Rebuild the binary/profile consistently or unset "
            "DYLD_LIBRARY_PATH before running." % (BIN, bindir, "\n  ".join(shadowed[:4]))
        )

CONFIGS = {
    "base": [],
    "allsps": ["--ReEvaluation=1", "--Preemption=1", "--PriorityAware=1",
               "--flows={trace}/mcm_flows_all_sps.csv"],
    "persps": ["--ReEvaluation=1", "--Preemption=1", "--PriorityAware=1",
               "--flows={trace}/mcm_flows_periodic_sps.csv"],
    "rcs": ["--Rcs=1"],
    "rcsrel": ["--Rcs=1", "--RcsPriorityAware=1", "--RcsRoundRelax=1"],
}

_log_lock = threading.Lock()


def log(msg):
    line = time.strftime("[%H:%M:%S] ") + msg
    with _log_lock:
        with open(os.path.join(OUT, "campaign.log"), "a") as f:
            f.write(line + "\n")
        print(line, flush=True)


def parse_seeds(spec):
    seeds = []
    for part in spec.split(","):
        if "-" in part:
            a, b = part.split("-")
            seeds.extend(range(int(a), int(b) + 1))
        else:
            seeds.append(int(part))
    return sorted(set(seeds))


def mcs_run(seed, density):
    return os.path.join(MCS, "logs/ns3export", "d%g_s%d" % (density, seed))


def trace_dir(seed, density):
    return os.path.join(ROOT, "traces", "mcm_d%g_s%d" % (density, seed))


def write_variants(trace):
    """mcm_flows_all_sps.csv: every class on SB-SPS.
    mcm_flows_periodic_sps.csv: cam/intent/execution on SB-SPS, negotiation dynamic."""
    src = os.path.join(trace, "mcm_flows.csv")
    with open(src, newline="") as f:
        rows = list(csv.reader(f))
    head, body = rows[0], rows[1:]
    sched = head.index("scheduling")
    name = head.index("name")
    for tag, flip in (("all_sps", None), ("periodic_sps", {"intent"})):
        dst = os.path.join(trace, "mcm_flows_%s.csv" % tag)
        if os.path.exists(dst):
            continue
        with open(dst, "w", newline="") as f:
            w = csv.writer(f, lineterminator="\r\n")
            w.writerow(head)
            for r in body:
                r = list(r)
                if flip is None or r[name] in flip:
                    r[sched] = "sps"
                w.writerow(r)


def stage_a(seed, density, duration, skip_sumo):
    run = mcs_run(seed, density)
    trace = trace_dir(seed, density)
    summary = os.path.join(run, "run_summary.json")
    if not os.path.exists(summary):
        if skip_sumo:
            log("s%d: SUMO run missing (%s) and --skip-sumo given" % (seed, run))
            return False
        log("s%d: SUMO run (density %g, %d s)" % (seed, density, duration))
        cmd = [os.path.join(MCS, ".venv/bin/python"), "run_simulation.py",
               "--density", str(density), "--seed", str(seed),
               "--duration", str(duration), "--out", run, "--fcd"]
        env = dict(os.environ, SUMO_HOME=SUMO_HOME)
        subprocess.run(cmd, cwd=MCS, env=env, check=True, capture_output=True)
    if not os.path.exists(os.path.join(trace, "meta.json")):
        log("s%d: trace export" % seed)
        cmd = [sys.executable, "tools/mcm/make_traces.py", "--run", run,
               "--net", os.path.join(MCS, "sim_config/twoWay6lanes.net.xml"),
               "--out", trace]
        subprocess.run(cmd, cwd=ROOT, check=True, capture_output=True)
    write_variants(trace)
    return True


RAW_LOGS = ("ReceivedLog.txt", "phyDebugShort.txt", "Impairments.txt",
            "SSPSlog.txt", "MacDropLog.txt", "ReEvaluationsLog.txt",
            "ReservationsLog.txt", "AppTxLog.txt", "RcsLog.txt",
            "RcsContentionLog.txt", "CBR_OutputFile.txt")


def gzip_logs(out):
    """Compress the bulky raw logs once the metrics CSVs are extracted.

    The notebook and session metrics read session_metrics.csv and metrics/,
    not the raw logs; gzip keeps them recoverable at ~1/10 of the size."""
    for name in RAW_LOGS:
        p = os.path.join(out, name)
        if os.path.exists(p) and os.path.getsize(p) > 1024 * 1024:
            subprocess.run(["gzip", "-f", p], check=False)


def replay(cfg, seed, density, duration):
    trace = trace_dir(seed, density)
    out = os.path.join(OUT, "%s_s%d" % (cfg, seed))
    if os.path.exists(os.path.join(out, ".done")):
        return "skip"
    t0 = time.time()
    extra = [a.format(trace=trace) for a in CONFIGS[cfg]]
    cmd = [BIN, "--trace=" + trace, "--simTime=%d" % duration, "--Urban=1",
           "--seed=%d" % seed, "--out=" + out + "/"] + extra + RESOURCE_FLAGS
    try:
        subprocess.run(cmd, cwd=ROOT, check=True, capture_output=True)
        subprocess.run([sys.executable, "tools/mcm/session_metrics.py",
                        "--trace", trace, "--results", out + "/"],
                       cwd=ROOT, check=True, capture_output=True)
        subprocess.run([sys.executable, "tools/qos/metrics.py", out + "/",
                        trace, "--warmup", "0", "--max-distance", str(duration),
                        "--out", os.path.join(out, "metrics/")],
                       cwd=ROOT, check=True, capture_output=True)
    except subprocess.CalledProcessError as e:
        detail = (e.stderr or b"")[-2000:] + (e.stdout or b"")[-500:]
        log("%s_s%d: FAILED (exit %d)\n%s"
            % (cfg, seed, e.returncode, detail.decode(errors="replace")))
        return "fail"
    gzip_logs(out)
    with open(os.path.join(out, ".done"), "w") as f:
        f.write("%s seed %d\n" % (cfg, seed))
    log("%s_s%d: done in %.1f min" % (cfg, seed, (time.time() - t0) / 60.0))
    return "done"


def status(seeds, configs, density):
    print("campaign status: %d runs expected (%d configs x %d seeds)"
          % (len(seeds) * len(configs), len(configs), len(seeds)))
    done = 0
    for cfg in configs:
        row = []
        for seed in seeds:
            out = os.path.join(OUT, "%s_s%d" % (cfg, seed))
            ok = os.path.exists(os.path.join(out, ".done"))
            done += ok
            row.append("s%d:%s" % (seed, "done" if ok else "----"))
        print("  %-7s %s" % (cfg, " ".join(row)))
    print("%d/%d done" % (done, len(seeds) * len(configs)))


def main():
    check_binary_library_consistency()
    ap = argparse.ArgumentParser()
    ap.add_argument("--seeds", default="1-10", help="e.g. 1-10 or 1,2,5")
    ap.add_argument("--configs", default=",".join(CONFIGS),
                    help="comma list of %s" % "|".join(CONFIGS))
    ap.add_argument("--density", type=float, default=0.3)
    ap.add_argument("--duration", type=int, default=300)
    ap.add_argument("--jobs", type=int, default=5, help="parallel ns-3 replays")
    ap.add_argument("--skip-sumo", action="store_true")
    ap.add_argument("--status", action="store_true")
    ap.add_argument("--gzip-done", action="store_true",
                    help="compress raw logs of finished runs only")
    ap.add_argument("--out-root", default="results/camp",
                    help="results folder, e.g. results/camp_d0.6_bw10")
    ap.add_argument("--channel-bw", type=float, default=None,
                    help="sidelink bandwidth in MHz (default: 20)")
    ap.add_argument("--subchannel", type=int, default=None,
                    help="subchannel size in RBs (default: 10)")
    args = ap.parse_args()

    global OUT, RESOURCE_FLAGS
    OUT = os.path.join(ROOT, args.out_root)
    if args.channel_bw is not None:
        RESOURCE_FLAGS.append("--ChannelBW=%g" % args.channel_bw)
    if args.subchannel is not None:
        RESOURCE_FLAGS.append("--SubChannel=%d" % args.subchannel)

    seeds = parse_seeds(args.seeds)
    configs = [c for c in args.configs.split(",") if c in CONFIGS]
    os.makedirs(OUT, exist_ok=True)
    if args.gzip_done:
        import glob as _glob
        for d in sorted(_glob.glob(os.path.join(OUT, "*_s*"))):
            if os.path.isdir(d) and os.path.exists(os.path.join(d, ".done")):
                gzip_logs(d)
        log("gzipped raw logs of finished runs")
        return
    if args.status:
        status(seeds, configs, args.density)
        return

    log("campaign start: seeds %s, configs %s, %d jobs"
        % (args.seeds, ",".join(configs), args.jobs))
    for seed in seeds:
        if not stage_a(seed, args.density, args.duration, args.skip_sumo):
            sys.exit(1)
    log("stage A complete: %d traces ready" % len(seeds))

    pending = [(cfg, seed) for cfg in configs for seed in seeds
               if not os.path.exists(os.path.join(
                   OUT, "%s_s%d" % (cfg, seed), ".done"))]
    log("stage B: %d replays pending" % len(pending))
    if pending:
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            futures = {pool.submit(replay, cfg, seed, args.density,
                                   args.duration): (cfg, seed)
                       for cfg, seed in pending}
            for fut in futures:
                fut.result()
    status(seeds, configs, args.density)
    log("campaign complete")


if __name__ == "__main__":
    main()
