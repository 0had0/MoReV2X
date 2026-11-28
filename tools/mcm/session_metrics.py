#!/usr/bin/env python3
"""Negotiation time and success rate of an MCM replay, from the MoReV2X logs.

    tools/mcm/session_metrics.py --trace traces/mcm_d0.3_s1 --results results/mcm

Answers, per negotiation session of the replayed coordinated run:
  - did every critical leg get through the Mode 2 channel?
      REQUEST  (RSU -> cooperator, any of the R3/R4 copies decoded),
      RESPONSE (cooperator -> RSU),
      ACKNOWLEDGMENT (RSU -> cooperator),
    Blind MAC retransmissions count: any txIndex that decodes wins.
  - what access latency did the air interface add to each leg?
  - the resulting negotiation time: the trace session time (the lossless
    protocol timing, incl. the 100-150 ms response policy latency) plus the
    winning-copy latency of each leg.

Writes session_metrics.csv next to the other results and prints the summary
against the lossless reference (100 % success, the trace negotiation times).

Inputs: <trace> from tools/mcm/make_traces.py (traffic.csv, roles.csv,
meta.json pointing at the source run), <results> from scratch/MCM
(AppTxLog.txt, ReceivedLog.txt, NodeMap.txt), and the source run's
messages.jsonl / negotiations.jsonl.
"""
import argparse
import csv
import json
import os
import sys

FLOW_INDEX = {"CAM": 0, "INTENT": 1, "EXECUTION_STATUS": 2, "REQUEST": 3,
              "RESPONSE": 4, "ACKNOWLEDGMENT": 5, "TERMINATION": 6, "CANCELLATION": 7}


def read_node_map(path):
    """ns-3 node id -> pool index (row order)."""
    ns3_to_pool = {}
    with open(path) as f:
        for i, row in enumerate(csv.reader(f)):
            if not row or row[0] == "node":
                continue
            ns3_to_pool[int(row[0])] = i
    return ns3_to_pool


def read_tx_log(path):
    """AppTxLog rows; returns list of (packet, ns3_node, flow, genTime)."""
    rows = []
    with open(path) as f:
        for row in csv.reader(f):
            if not row:
                continue
            rows.append((int(row[0]), int(row[1]), int(row[2]), float(row[5])))
    return rows


def read_receptions(path):
    """packetID -> {(rxID): (rxTime, latency) of the first decoded copy}."""
    best = {}
    with open(path) as f:
        for row in csv.reader(f):
            if len(row) < 11:
                continue
            packet, rx = int(row[1]), int(row[4])
            if row[5] != "1":
                continue
            rx_time, latency = float(row[0]), float(row[10])
            cur = best.get((packet, rx))
            if cur is None or rx_time < cur[0]:
                best[(packet, rx)] = (rx_time, latency)
    return best


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--trace", required=True, help="trace folder of tools/mcm/make_traces.py")
    ap.add_argument("--results", required=True, help="results folder of scratch/MCM")
    args = ap.parse_args()

    meta = json.load(open(os.path.join(args.trace, "meta.json")))
    run_dir = meta["source_run"]
    ns3_to_pool = read_node_map(os.path.join(args.results, "NodeMap.txt"))
    pool_to_ns3 = {p: n for n, p in ns3_to_pool.items()}

    # 1. traffic.csv row -> ns-3 packet id + session: the k-th logged event of a
    #    (node, flow) is sent by the k-th app packet of that pair. Same-time
    #    events keep file order on both sides (stable sort by time only), so the
    #    zip gives each concurrent same-flow message its own packet id -- a
    #    time-keyed dict would collapse a same-instant pair onto one pid and
    #    attribute both sessions' legs to the surviving packet.
    events = {}   # (pool_node, flow) -> [(time, size, session)]
    with open(os.path.join(args.trace, "traffic.csv")) as f:
        for row in csv.DictReader(f):
            sess = row.get("session_id") or None
            if sess is not None:
                sess = int(sess)   # messages.jsonl carries session ids as ints
            events.setdefault((int(row["node_id"]), int(row["flow"])), []).append(
                (float(row["time_s"]), int(row["app_bytes"]), sess))
    packets = {}  # (pool_node, flow) -> [(genTime, packetId)]
    t_max = 0.0
    for packet, ns3_node, flow, gen in read_tx_log(os.path.join(args.results, "AppTxLog.txt")):
        pool = ns3_to_pool[ns3_node]
        packets.setdefault((pool, flow), []).append((gen, packet))
        t_max = max(t_max, gen)
    for key in set(events) | set(packets):
        # only the events inside the simulated window were sent
        events[key] = [e for e in events[key] if e[0] <= t_max + 1e-9]
        packets.setdefault(key, [])
        events[key].sort(key=lambda e: e[0])    # stable: ties keep file order
        packets[key].sort(key=lambda p: p[0])   # stable: ties keep send order
        if len(events[key]) != len(packets[key]):
            sys.exit("packet join mismatch for %s: %d events vs %d packets"
                     % (key, len(events[key]), len(packets[key])))
    packet_of = {}        # (pool, flow) -> {round(t,3): pid}   legacy fallback
    session_packets = {}  # (pool, flow) -> {session: {round(t,3): pid}}
    for key in events:
        by_time, by_session = {}, {}
        for (t, _s, sess), (_g, pid) in zip(events[key], packets[key]):
            by_time[round(t, 3)] = pid
            if sess:
                by_session.setdefault(sess, {})[round(t, 3)] = pid
        packet_of[key] = by_time
        session_packets[key] = by_session

    def pid_for(pool, flow, session, t):
        """Packet id of one logged message: session-attributed when the trace
        carries session ids, legacy time-keyed otherwise."""
        key = (pool, flow)
        if session and session in session_packets.get(key, {}):
            return session_packets[key][session].get(round(t, 3))
        return packet_of.get(key, {}).get(round(t, 3))

    # 2. receptions: best decoded copy per (packet, rx)
    decoded = read_receptions(os.path.join(args.results, "ReceivedLog.txt"))

    # 3. session legs from the source run's message log
    rsu_pool = meta["nodes"] - 1
    rsu_ns3 = pool_to_ns3[rsu_pool]
    legs = {}  # session_id -> {"REQUEST": [...], "RESPONSE": [...], "ACKNOWLEDGMENT": [...]}
    with open(os.path.join(run_dir, "messages.jsonl")) as f:
        for line in f:
            m = json.loads(line)
            if m.get("session_id") is None:
                continue
            if m["msg_type"] not in ("REQUEST", "RESPONSE", "ACKNOWLEDGMENT"):
                continue
            flow = FLOW_INDEX[m["msg_type"]]
            pool = rsu_pool if m["station"] == "RSU-intersection" else None
            if pool is None:
                # vehicle-originated: find the pool node by station id via roles
                continue
            legs.setdefault(m["session_id"], {}).setdefault(m["msg_type"], []).append(
                (m["t"], pid_for(rsu_pool, flow, m["session_id"], m["t"])))
    # vehicle-originated legs need the station->pool map
    station_pool = {}
    with open(os.path.join(args.trace, "roles.csv")) as f:
        for row in csv.DictReader(f):
            station_pool[row["sumo_id"]] = int(row["node_id"])
    with open(os.path.join(run_dir, "messages.jsonl")) as f:
        for line in f:
            m = json.loads(line)
            if m.get("session_id") is None or m["station"] == "RSU-intersection":
                continue
            if m["msg_type"] not in ("RESPONSE", "ACKNOWLEDGMENT"):
                continue
            flow = FLOW_INDEX[m["msg_type"]]
            legs.setdefault(m["session_id"], {}).setdefault(m["msg_type"], []).append(
                (m["t"], pid_for(station_pool[m["station"]], flow, m["session_id"], m["t"])))

    # 4. session metrics
    rows, n_ok, n_total = [], 0, 0
    air_times = []
    with open(os.path.join(run_dir, "negotiations.jsonl")) as f:
        for line in f:
            s = json.loads(line)
            sid = s["session_id"]
            coop_pool = station_pool.get(s["cooperator"])
            if coop_pool is None or sid not in legs:
                continue
            coop_ns3 = pool_to_ns3[coop_pool]
            reqs = legs[sid].get("REQUEST", [])
            resp = legs[sid].get("RESPONSE", [])
            ack = legs[sid].get("ACKNOWLEDGMENT", [])
            if any(p is None for p in [r[1] for r in reqs] + [r[1] for r in resp] + [r[1] for r in ack]):
                continue  # outside the simulated window
            if not reqs or not resp or not ack:
                continue
            n_total += 1
            # REQUEST: any copy decoded by the cooperator wins (R3/R4 redundancy)
            req_win = None
            for _t, pid in reqs:
                hit = decoded.get((pid, coop_ns3))
                if hit is not None and (req_win is None or hit[0] < req_win[0]):
                    req_win = hit
            resp_win = decoded.get((resp[0][1], rsu_ns3))
            ack_win = decoded.get((ack[0][1], coop_ns3))
            ok = req_win is not None and resp_win is not None and ack_win is not None
            air = sum(w[1] for w in (req_win, resp_win, ack_win) if w is not None)
            if ok:
                n_ok += 1
                air_times.append(air)
            rows.append({
                "session": sid,
                "cooperator": s["cooperator"],
                "trace_time_s": s["negotiation_time_s"],
                "req_ok": int(req_win is not None),
                "resp_ok": int(resp_win is not None),
                "ack_ok": int(ack_win is not None),
                "success": int(ok),
                "air_latency_s": round(air, 4),
                "negotiation_time_s": round(s["negotiation_time_s"] + air, 4),
            })

    out = os.path.join(args.results, "session_metrics.csv")
    with open(out, "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0].keys()) if rows else
                               ["session", "cooperator", "trace_time_s", "req_ok",
                                "resp_ok", "ack_ok", "success", "air_latency_s",
                                "negotiation_time_s"])
        writer.writeheader()
        writer.writerows(rows)

    trace_times = [r["trace_time_s"] for r in rows]
    ok_rows = [r for r in rows if r["success"]]
    print("sessions evaluated        : %d" % n_total)
    print("session success rate      : %.1f %%  (lossless reference: 100 %%)"
          % (100 * n_ok / max(n_total, 1)))
    if trace_times:
        print("negotiation time, trace   : mean %.1f ms, p95 %.1f ms"
              % (1000 * sum(trace_times) / len(trace_times),
                 1000 * sorted(trace_times)[min(int(0.95 * len(trace_times)), len(trace_times) - 1)]))
    if ok_rows:
        t = [r["negotiation_time_s"] for r in ok_rows]
        print("negotiation time, ns-3    : mean %.1f ms, p95 %.1f ms"
              % (1000 * sum(t) / len(t), 1000 * sorted(t)[min(int(0.95 * len(t)), len(t) - 1)]))
    if air_times:
        print("air-interface latency added: mean %.2f ms, max %.2f ms"
              % (1000 * sum(air_times) / len(air_times), 1000 * max(air_times)))
    print("wrote " + out)


if __name__ == "__main__":
    main()
