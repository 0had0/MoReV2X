#!/usr/bin/env python3
"""Convert a coordinated MCS-Smart-Intersection run into a MoReV2X trace.

    tools/mcm/make_traces.py --run <mcs>/logs/ns3export/d0.3_s1 \
        --net <mcs>/sim_config/twoWay6lanes.net.xml --out traces/mcm_d0.3_s1

The run folder is an output of MCS-Smart-Intersection's
`run_simulation.py --fcd` (Observer + Monitor: rules R1-R8 traffic generation,
RSU-coordinated negotiation). The trace replays that run in ns-3:
mobility from the FCD, traffic from messages.jsonl, one packet per logged
message, on the NR sidelink Mode 2 stack of scratch/MCM.cc.

Writes into --out:
  trace.csv      time,node_id,x,y,speed  on a 0.1 s grid. node_id 0..V-1 are
                 the vehicles in order of first appearance, node V is the RSU,
                 static at the junction for the whole run.
  roles.csv      node_id,sumo_id,role,group,position  (role car or rsu)
  traffic.csv    node_id,time_s,flow,app_bytes,session_id  one row per logged
                 message; session_id is empty for non-negotiation messages.
                 REQUEST/RESPONSE/ACK/TERM/CANCEL and EXECUTION_STATUS carry
                 their MCM session id (execution status is per-session, so
                 EXEC also takes the RLC per-session flush path); it lets the
                 RLC keep the freshest SDU per session;
                 flow indexes the rows of mcm_flows.csv
  mcm_flows.csv  the 23-column flows file of scratch/MCM.cc: one MCM message
                 class per row with the PPPP, PDB, RRI, scheduling, blind
                 retransmissions and the RLC queue policy of the study
                 (keep_newest: 1 for the state broadcasts, 0 for the
                 transactional negotiation legs - see KeepOnlyNewestSdu)
  buildings.csv  id,x0 y0 x1 y1 ...  four corner blocks around the junction
                 (TR 37.885 urban NLOSv), read by --Urban of scratch/MCM.cc
  meta.json      node counts, duration, class map, per-class message counts
  sumo/          the SUMO scenario files, for a sumo-gui replay
"""
import argparse
import csv
import json
import math
import os
import shutil
import sys
import xml.etree.ElementTree as ET

# flow index -> class parameters of scratch/MCM.cc (23 columns, see ReadFlows):
# name,pqi,priority,pdb_ms,per,gbr,roles,share,model,period_ms,exp_mean_ms,
# event_rate,burst,burst_interval_ms,sizes,size_probs,reservation_size,rri_ms,
# scheduling,stack_delay_ms,stack_jitter_ms,retx,keep_newest
# Priorities are the study's PPPP (3 negotiation, 4 execution, 5 CAM/intent);
# blind retransmissions match the BLER study: 2 retx (K = 3 attempts) for the
# negotiation classes, none for the periodic broadcasts.
# keep_newest: 1 for the periodic state broadcasts (freshness by replacement),
# 0 for the transactional negotiation legs: the LCG-aware Mode 2 MAC now sizes
# grants from the head SDU, discards PDB-expired SDUs (TS 38.321 5.22.1.3) and
# drains multi-SDU queues one head per grant (5.22.1.4), so simultaneous
# negotiation sessions no longer overwrite each other's queued messages.
FLOW_CLASSES = [
    ("CAM",           "cam",           5, 100, "sps",     0, 200, 1),
    ("INTENT",        "intent",        5, 100, "dynamic", 0, 329, 1),
    ("EXECUTION_STATUS", "execution",  4, 100, "sps",     0, 329, 1),
    ("REQUEST", "request", 3, 100, "dynamic", 0, 608, 1),
    ("RESPONSE", "response", 3, 100, "dynamic", 2, 190, 0),
    ("ACKNOWLEDGMENT", "acknowledgment", 3, 100, "dynamic", 2, 190, 0),
    ("TERMINATION", "termination", 3, 100, "dynamic", 2, 190, 0),
    ("CANCELLATION", "cancellation", 3, 100, "dynamic", 2, 190, 0),
]


def flow_row(idx, name, pppp, pdb_ms, scheduling, retx, size, keep_newest):
    model = "periodic" if scheduling == "sps" else "event"
    period = 100 if scheduling == "sps" else 0
    rri = max(pdb_ms, 100)
    return [name, 20 + pppp, pppp, pdb_ms, 0.5, 0, "car|rsu", 1.0, model,
            period, 0, 0, 0, 0, size, 1.0, size, rri, scheduling, 0, 0, retx, keep_newest]


def junction_position(net_file):
    root = ET.parse(net_file).getroot()
    for j in root.iter("junction"):
        if j.get("id") == "junction":
            return float(j.get("x")), float(j.get("y"))
    for j in root.iter("junction"):
        if j.get("type") not in ("internal", "dead_end"):
            return float(j.get("x")), float(j.get("y"))
    return 0.0, 0.0


def road_half_width(net_file):
    """Half width of the road corridors: max |offset| over all lanes."""
    half = 0.0
    root = ET.parse(net_file).getroot()
    for lane in root.iter("lane"):
        pts = [tuple(float(v) for v in p.split(","))
               for p in lane.get("shape").split()]
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            if abs(y1 - y0) < 1e-6:          # parallel to the x axis
                half = max(half, abs(y0), abs(y1))
            if abs(x1 - x0) < 1e-6:          # parallel to the y axis
                half = max(half, abs(x0), abs(x1))
    return half + 1.6                        # lane width margin


def buildings(net_file):
    """Four corner blocks between the arms, set back from the road edges."""
    jx, jy = junction_position(net_file)
    half = road_half_width(net_file)
    setback, depth = 5.0, 100.0
    blocks = []
    for sx, sy in ((1, 1), (1, -1), (-1, -1), (-1, 1)):
        x0, x1 = sx * (half + setback), sx * (half + setback + depth)
        y0, y1 = sy * (half + setback), sy * (half + setback + depth)
        blocks.append([(x0, y0), (x1, y0), (x1, y1), (x0, y1)])
    return [(jx, jy) for _ in [0]], blocks, (jx, jy)


def write_buildings_csv(path, blocks):
    with open(path, "w", newline="") as f:
        writer = csv.writer(f)
        for n, corners in enumerate(blocks):
            writer.writerow(["building%d" % n] +
                            ["%.2f" % v for c in corners for v in c])


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--run", required=True, help="MCS-Smart-Intersection run dir (with fcd.xml, messages.jsonl)")
    ap.add_argument("--net", required=True, help="SUMO net file of the scenario")
    ap.add_argument("--sumo-dir", default=None, help="SUMO scenario dir to copy for sumo-gui replay (default: dir of --net)")
    ap.add_argument("--out", required=True, help="output trace folder")
    ap.add_argument("--interval", type=float, default=0.1, help="mobility grid, s")
    ap.add_argument("--duration", type=float, default=None, help="default: run_summary duration")
    args = ap.parse_args()

    fcd = os.path.join(args.run, "fcd.xml")
    messages = os.path.join(args.run, "messages.jsonl")
    summary = json.load(open(os.path.join(args.run, "run_summary.json")))
    duration = args.duration or summary["meta"]["duration_s"]
    os.makedirs(args.out, exist_ok=True)

    # ---------------------------------------------------------------- mobility
    ids, roles = {}, []
    rows = []
    with open(os.path.join(args.out, "trace.csv"), "w", newline="") as trace_file:
        trace = csv.writer(trace_file)
        trace.writerow(["time", "node_id", "x", "y", "speed"])
        bucket_time, bucket = None, {}
        for _, step in ET.iterparse(fcd, events=("end",)):
            if step.tag != "timestep":
                continue
            time = float(step.get("time"))
            if time > duration + 1e-9:
                break
            t = round(math.floor(time / args.interval) * args.interval, 3)
            if t != bucket_time:
                for vid, (x, y, speed) in bucket.items():
                    trace.writerow(["%.1f" % bucket_time, ids[vid], x, y, speed])
                bucket_time, bucket = t, {}
            for vehicle in step.iter("vehicle"):
                vid = vehicle.get("id")
                if vid not in ids:
                    ids[vid] = len(ids)
                    roles.append([ids[vid], vid, "car", -1, -1])
                bucket[vid] = (vehicle.get("x"), vehicle.get("y"), vehicle.get("speed"))
            step.clear()
        for vid, (x, y, speed) in bucket.items():
            trace.writerow(["%.1f" % bucket_time, ids[vid], x, y, speed])

    # RSU: static node, present for the whole run (two rows, like tools/qos)
    rsu_node = len(ids)
    jx, jy = junction_position(args.net)
    roles.append([rsu_node, "RSU-intersection", "rsu", -1, -1])
    with open(os.path.join(args.out, "trace.csv"), "a", newline="") as trace_file:
        trace = csv.writer(trace_file)
        for time in (0.0, duration + 5.0):
            trace.writerow(["%.1f" % time, rsu_node, "%.2f" % jx, "%.2f" % jy, "0"])

    with open(os.path.join(args.out, "roles.csv"), "w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["node_id", "sumo_id", "role", "group", "position"])
        writer.writerows(roles)

    # ---------------------------------------------------------------- traffic
    flows = {}
    for idx, (msg_type, *_rest) in enumerate(FLOW_CLASSES):
        flows[msg_type] = idx
    counts = {msg_type: 0 for msg_type in flows}
    traffic_rows = []
    with open(messages) as f:
        for line in f:
            m = json.loads(line)
            if m["t"] > duration:
                break
            station = m["station"]
            node = ids.get(station, rsu_node if station == "RSU-intersection" else None)
            if node is None:
                sys.exit("station %s not in the FCD and not the RSU" % station)
            traffic_rows.append([node, "%.3f" % m["t"], flows[m["msg_type"]], m["app_bytes"],
                                 m["session_id"] if m["session_id"] is not None else ""])
            counts[m["msg_type"]] += 1
    with open(os.path.join(args.out, "traffic.csv"), "w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["node_id", "time_s", "flow", "app_bytes", "session_id"])
        writer.writerows(traffic_rows)

    # ---------------------------------------------------------------- classes
    with open(os.path.join(args.out, "mcm_flows.csv"), "w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["name", "pqi", "priority", "pdb_ms", "per", "gbr", "roles", "share",
                         "model", "period_ms", "exp_mean_ms", "event_rate", "burst",
                         "burst_interval_ms", "sizes", "size_probs", "reservation_size",
                         "rri_ms", "scheduling", "stack_delay_ms", "stack_jitter_ms", "retx",
                         "keep_newest"])
        for idx, (msg_type, name, pppp, pdb, scheduling, retx, size, keep) in enumerate(FLOW_CLASSES):
            writer.writerow(flow_row(idx, name, pppp, pdb, scheduling, retx, size, keep))

    # ---------------------------------------------------------------- buildings
    _, blocks, _ = buildings(args.net)
    write_buildings_csv(os.path.join(args.out, "buildings.csv"), blocks)

    # ---------------------------------------------------------------- meta + sumo
    meta = {
        "source_run": os.path.abspath(args.run),
        "source_net": os.path.abspath(args.net),
        "duration_s": duration,
        "interval_s": args.interval,
        "vehicles": len(ids),
        "rsu": 1,
        "nodes": len(ids) + 1,
        "messages": sum(counts.values()),
        "counts": counts,
        "flows": {name: idx for idx, (name, *_r) in enumerate(FLOW_CLASSES)},
    }
    with open(os.path.join(args.out, "meta.json"), "w") as f:
        json.dump(meta, f, indent=2)

    sumo_dir = args.sumo_dir or os.path.dirname(args.net)
    dest = os.path.join(args.out, "sumo")
    os.makedirs(dest, exist_ok=True)
    for name in sorted(os.listdir(sumo_dir)):
        if name.endswith((".xml", ".sumocfg", ".cfg")):
            shutil.copy(os.path.join(sumo_dir, name), dest)

    print("wrote %s: %d vehicles + 1 RSU, %d messages, %d trace rows, %d buildings"
          % (args.out, len(ids), sum(counts.values()),
             sum(1 for _ in open(os.path.join(args.out, "trace.csv"))) - 1, len(blocks)))


if __name__ == "__main__":
    main()
