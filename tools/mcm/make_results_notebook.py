#!/usr/bin/env python3
"""Generate docs/notebooks/20_mcm_replay_results.ipynb and execute it.

Compares the three MCM replay runs of the smart-intersection trace on the
NR sidelink Mode 2 stack:

  baseline   results/mcm              scheduling as the study: CAM/EXEC SPS,
                                       INTENT + negotiation dynamic, no
                                       re-evaluation, pre-emption or
                                       priority-aware sensing
  run A      results/mcmA_allsps      SB-SPS for all 8 classes, re-evaluation
                                       + pre-emption + priority-aware sensing
  run B      results/mcmB_periodicsps SB-SPS for the periodic classes
                                       (CAM/INTENT/EXEC), dynamic for the
                                       aperiodic (negotiation), re-evaluation
                                       + pre-emption + priority-aware sensing

against the lossless reference of the coordinated SUMO run (100 % session
success, 146 ms mean negotiation time) and the analytic study of the
MCS-Smart-Intersection repo.

Data: session_metrics.csv and metrics/{flows,causes,cbr_time}.csv of each run.

Run:  .venv/bin/python tools/mcm/make_results_notebook.py   (from repo root)
"""

import os
import sys

import nbformat
from nbclient import NotebookClient

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
PATH = os.path.join(REPO, "docs", "notebooks", "20_mcm_replay_results.ipynb")

cells = []


def md(src):
    cells.append({"cell_type": "markdown", "metadata": {}, "source": src})


def code(src):
    cells.append({"cell_type": "code", "metadata": {}, "execution_count": None,
                  "outputs": [], "source": src})


md("""# 20. MCM smart-intersection replay: scheduler-mechanism comparison

The adapter of `tools/mcm/` replays a coordinated SUMO run of the
MCS-Smart-Intersection study message-for-message on the MoReV2X NR sidelink
Mode 2 stack (see `tools/mcm/README.md`). This notebook compares three
replays of the **same trace** (baseline density 0.30, 300 s, 122,042
messages, 102 negotiation sessions, one static RSU node at the junction):

| run | scheduling | re-evaluation | pre-emption | priority-aware sensing |
|---|---|---|---|---|
| baseline | CAM/EXEC SB-SPS, INTENT + negotiation dynamic | off | off | off |
| A (all SPS) | SB-SPS for all 8 classes | on | on | on |
| B (periodic SPS) | SB-SPS for CAM/INTENT/EXEC, dynamic for the negotiation classes | on | on | on |
| C (RCS) | Repeated Contention Scheduling (Rolich et al., MAIN 2026) replaces Mode 2 sensing for every class: tone contention, Tf = 10 ms frames, 1 ms contention time, 1 group, 3 rounds, one transmission per packet | off | off | off |

All classes carry the study's PPPP (3 negotiation, 4 execution, 5 CAM/INTENT),
PDB (100 ms; TERM/CANCEL 500 ms) and blind retransmissions (2 on the
negotiation classes, K = 3 as in the study's BLER sweep).

**Lossless reference** (the coordinated SUMO run itself): every session
completed, mean negotiation time 146 ms (p95 168 ms).

**The question**: do the Mode 2 v4 mechanisms (re-evaluation, pre-emption,
priority-aware sensing) and moving the negotiation classes onto SB-SPS
recover the sessions that plain Mode 2 loses?""")

code('''import json
import os

import matplotlib.pyplot as plt
import numpy as np
import pandas as pd

pd.set_option("display.width", 160)

RUNS = {
    "baseline": ("results/mcm", "plain Mode 2"),
    "A: all SB-SPS": ("results/mcmA_allsps", "SB-SPS + reeval + preempt + prio-aware"),
    "B: periodic SB-SPS": ("results/mcmB_periodicsps", "periodic SPS, aperiodic dynamic + mechanisms"),
    "C: RCS": ("results/mcmR_rcs", "Repeated Contention Scheduling, one transmission per packet"),
}
sessions = {label: pd.read_csv(os.path.join(d, "session_metrics.csv"))
            for label, (d, _c) in RUNS.items()}
flows = {label: pd.read_csv(os.path.join(d, "metrics", "flows.csv"))
         for label, (d, _c) in RUNS.items()}
causes = {label: pd.read_csv(os.path.join(d, "metrics", "causes.csv"))
          for label, (d, _c) in RUNS.items()}
cbr = {label: pd.read_csv(os.path.join(d, "metrics", "cbr_time.csv"))
       for label, (d, _c) in RUNS.items()}
print("loaded", len(sessions), "runs")''')

md("""## 1. Session outcomes

Success = every critical leg of the REQ -> RESP -> ACK chain decoded by its
intended receiver (REQUEST: any R3/R4 copy, blind retransmissions count;
RESPONSE: by the RSU; ACK: by the cooperator).""")

code('''rows = []
for label, s in sessions.items():
    rows.append({
        "run": label,
        "sessions": len(s),
        "success rate [%]": 100 * s.success.mean(),
        "REQUEST lost": int((s.req_ok == 0).sum()),
        "RESPONSE lost": int((s.resp_ok == 0).sum()),
        "ACK lost": int((s.ack_ok == 0).sum()),
        "ns-3 negotiation time, mean [ms]": 1000 * s[s.success == 1].negotiation_time_s.mean(),
        "ns-3 negotiation time, p95 [ms]": 1000 * s[s.success == 1].negotiation_time_s.quantile(0.95),
        "air latency, mean [ms]": 1000 * s[s.success == 1].air_latency_s.mean(),
    })
outcomes = pd.DataFrame(rows).set_index("run")
outcomes.round(1)''')

code('''# which sessions fail: identical across runs, or config-dependent?
pivot = pd.DataFrame({label: s.set_index("session").success for label, s in sessions.items()})
pivot.columns.name = "run"
failed = {label: set(pivot.index[pivot[label] == 0]) for label in pivot.columns}
base_failed = failed["baseline"]
print("failed sessions, baseline:", len(base_failed), "of", len(pivot))
for label, f in failed.items():
    print(f"{label:20s} failed {len(f):3d}  same as baseline: {len(f & base_failed):3d}")
print()
print("sessions failing in ALL runs :", len(set.intersection(*failed.values())))
print("sessions failing in NO run   :", len(pivot[(pivot == 1).all(axis=1)]))
print("sessions recovered by A or B :", len(base_failed - failed["A: all SB-SPS"] - failed["B: periodic SB-SPS"]))

fig, ax = plt.subplots(figsize=(6.5, 3.4))
data = [[("REQ", s.req_ok), ("RESP", s.resp_ok), ("ACK", s.ack_ok)] for s in sessions.values()]
x = np.arange(3)
w = 0.25
for i, (label, s) in enumerate(sessions.items()):
    ax.bar(x + (i - (len(sessions) - 1) / 2) * w, [(s.req_ok == 0).sum(), (s.resp_ok == 0).sum(), (s.ack_ok == 0).sum()],
           w, label=label)
ax.set_xticks(x, ["REQUEST lost", "RESPONSE lost", "ACK lost"])
ax.set_ylabel("Sessions with the leg lost [count]")
ax.set_title("Which leg of the chain breaks, per run (102 sessions)")
ax.grid(alpha=0.3, axis="y"); ax.legend()
plt.tight_layout(); plt.show()''')

md("""## 2. Negotiation time

The trace time is the lossless protocol timing (including the 100-150 ms
response policy latency); the ns-3 time adds the air-interface latency of
the winning copies (Mode 2 access + propagation). The rules doc quotes
100-200 ms as the reference band.""")

code('''fig, axes = plt.subplots(1, 2, figsize=(12, 3.8))
for ax, col, title, ylabel in [
    (axes[0], "trace_time_s", "Lossless session time (identical in all runs)", "Session time [ms]"),
    (axes[1], "negotiation_time_s", "Negotiation time with the air interface added (successful sessions)", "Negotiation time [ms]"),
]:
    data = [1000 * sessions[l][sessions[l].success == 1][col] for l in sessions]
    bp = ax.boxplot(data, patch_artist=True)
    ax.set_xticks(range(1, len(data) + 1), list(sessions.keys()))
    for patch, color in zip(bp["boxes"], ["C0", "C1", "C2"]):
        patch.set_facecolor(color)
    ax.axhspan(100, 200, alpha=0.15, color="g", label="doc reference: 100-200 ms")
    ax.set_title(title)
    ax.set_ylabel(ylabel)
    ax.grid(alpha=0.3, axis="y")
axes[0].legend(loc="lower right")
plt.tight_layout(); plt.show()

air = pd.DataFrame({label: 1000 * s[s.success == 1].air_latency_s for label, s in sessions.items()})
air.describe().round(1)''')

md("""## 3. Per-class link quality (the MoReV2X QoS metrics)

`tools/qos/metrics.py` computes per class: attempts, PDR, QoS-PDR (decoded
within the PDB), collision rate, hidden-node ratios, latency percentiles and
occupancy. PDR here is over Tx-Rx pairs up to 300 m (any decoded copy).""")

code('''cols = ["name", "priority", "pdb_ms", "packets", "attempts", "pdr", "qos_pdr",
        "collision_rate", "hnir", "latency_p50_ms", "latency_p99_ms", "occupancy"]
# side-by-side PDR / QoS-PDR / collision rate
for metric in ["pdr", "qos_pdr", "collision_rate"]:
    tab = pd.DataFrame({label: f.set_index("name")[metric] for label, f in flows.items()})
    print(f"=== {metric}")
    print(tab.round(3))
    print()''')

code('''fig, axes = plt.subplots(1, 3, figsize=(13.5, 3.6))
order = ["cam", "intent", "execution", "request", "response", "acknowledgment", "termination"]
for ax, metric, title, ylabel in [
    (axes[0], "pdr", "PDR per class (any copy, <= 300 m)", "PDR [fraction]"),
    (axes[1], "qos_pdr", "QoS-PDR per class (within PDB)", "QoS-PDR [fraction]"),
    (axes[2], "collision_rate", "Collision loss rate per class", "Collision losses / attempts"),
]:
    x = np.arange(len(order))
    w = 0.25
    for i, (label, f) in enumerate(flows.items()):
        v = f.set_index("name").reindex(order)[metric]
        ax.bar(x + (i - (len(flows) - 1) / 2) * w, v, w, label=label)
    ax.set_xticks(x, [o[:6] for o in order], rotation=30)
    ax.set_title(title)
    ax.set_ylabel(ylabel)
    ax.grid(alpha=0.3, axis="y")
axes[0].legend(fontsize=8)
plt.tight_layout(); plt.show()''')

md("""## 4. Why the mechanisms did not move the needle

Root causes of failed attempts per class (`causes.csv`), the re-evaluation
and pre-emption counters, and the CBR.""")

code('''# root causes of lost attempts, negotiation classes, per run
neg = ["request", "response", "acknowledgment", "termination"]
for label, c in causes.items():
    flow_name = flows[label].set_index("flow")["name"]
    c = c.copy()
    c["name"] = c.flow.map(flow_name)
    t = c[c.name.isin(neg)].groupby("cause").count().rename(columns={"count": label})
    print(f"=== {label}: causes of lost attempts (negotiation classes)")
    print(t[[label]].T)
    print()

# did the mechanisms even fire? occupancy and counters per class
for metric in [c for c in flows["baseline"].columns if "reeval" in c or "preempt" in c]:
    tab = pd.DataFrame({label: f.set_index("name")[metric] for label, f in flows.items()})
    print(f"=== {metric}")
    print(tab.fillna(0).astype(int))
    print()''')

code('''fig, ax = plt.subplots(figsize=(6.5, 3.2))
for label, c in cbr.items():
    ax.plot(c["time"], c["mean"], label=label, lw=1)
ax.set_xlabel("Simulation time [s]")
ax.set_ylabel("Mean CBR over UEs [fraction]")
ax.set_title("Channel busy ratio (identical trace, identical load)")
ax.grid(alpha=0.3); ax.legend()
plt.tight_layout(); plt.show()
pd.DataFrame({label: {"CBR mean": c["mean"].mean(), "CBR p99": c["mean"].quantile(0.99)}
              for label, c in cbr.items()}).round(3)''')

md("""## 5. Forensics on the failed ACK legs

All runs lose the ACK leg only (REQUEST/RESPONSE: 0 losses). For every
failed ACK: was the packet decoded by *anyone* (the RSU -> air path worked
and only the cooperator missed it), and what did the cooperator's radio
see (reception rows, loss type, distance)? No reception row at all at the
cooperator points at half-duplex (it was transmitting) or being off.""")

code('''from collections import defaultdict

def ack_forensics(label, run_dir):
    meta = json.load(open("traces/mcm_d0.3_s1/meta.json"))
    ns3_to_pool = {}
    for i, row in enumerate(open(os.path.join(run_dir, "NodeMap.txt"))):
        f = row.strip().split(",")
        if f and f[0] != "node":
            ns3_to_pool[int(f[0])] = i
    pool_to_ns3 = {p: n for n, p in ns3_to_pool.items()}
    station_pool = {r.split(",")[1]: int(r.split(",")[0])
                    for r in list(open("traces/mcm_d0.3_s1/roles.csv"))[1:] if r.strip()}
    coop_ns3 = {}
    for line in open(os.path.join(meta["source_run"], "negotiations.jsonl")):
        n = json.loads(line)
        coop_ns3[n["session_id"]] = pool_to_ns3[station_pool[n["cooperator"]]]
    # ACK event of the RSU <-> its packet id (both chronological, packet-exact replay)
    rsu_ns3 = pool_to_ns3[meta["nodes"] - 1]
    tx = sorted((float(f[5]), int(f[0])) for f in
                (l.split(",") for l in open(os.path.join(run_dir, "AppTxLog.txt")))
                if len(f) > 5 and int(f[2]) == 5 and int(f[1]) == rsu_ns3)
    ev = sorted((m for m in
                 (json.loads(l) for l in open(os.path.join(meta["source_run"], "messages.jsonl")))
                 if m["msg_type"] == "ACKNOWLEDGMENT" and m.get("session_id") is not None),
                key=lambda m: m["t"])
    ack_packet = {m["session_id"]: (pid, m["t"] + 0.0) for m, (_g, pid) in zip(ev, tx)}
    ack_gen = {pid: g for _m, (g, pid) in zip(ev, tx)}
    s = sessions[label]
    failed = set(s.index[s.ack_ok == 0])
    want = {ack_packet[sid][0] for sid in failed if sid in ack_packet}
    packet_session = {pid: sid for sid, (pid, _g) in ack_packet.items()}
    decoded_any, loss_at_coop, dist_at_coop, rows_at_coop = set(), defaultdict(int), [], set()
    coop_txing = defaultdict(bool)
    for line in open(os.path.join(run_dir, "ReceivedLog.txt")):
        f = line.split(",")
        if len(f) < 11:
            continue
        packet, rx = int(f[1]), int(f[4])
        dec, loss = f[5] == "1", int(f[6])
        rx_time = float(f[0])
        if packet in want:
            sid = packet_session[packet]
            if dec:
                decoded_any.add(packet)
            elif rx == coop_ns3[sid]:
                loss_at_coop[loss] += 1
                dist_at_coop.append(float(f[2]))
                rows_at_coop.add(packet)
    # second pass: cooperator as transmitter during the failed ACK windows
    windows = {coop_ns3[packet_session[pid]]: (ack_gen[pid], pid)
               for pid in want}
    tx_hit = set()
    for line in open(os.path.join(run_dir, "ReceivedLog.txt")):
        f = line.split(",")
        if len(f) < 11:
            continue
        txid, rx_time, packet = int(f[3]), float(f[0]), int(f[1])
        if packet in want:
            continue
        for coop, (g, pid) in windows.items():
            if txid == coop and g - 0.002 <= rx_time <= g + 0.035:
                tx_hit.add(pid)
    return {
        "failed ACKs": len(want),
        "decoded by someone": len(decoded_any),
        "no reception row at coop": len(want - rows_at_coop),
        "loss types at coop (undecoded)": dict(sorted(loss_at_coop.items())),
        "coop distance, mean m": round(sum(dist_at_coop) / len(dist_at_coop), 1) if dist_at_coop else None,
        "coop TXing during the ACK window": len(tx_hit),
    }

for label, (d, _c) in RUNS.items():
    print("===", label)
    print(ack_forensics(label, d))''')

md("""## 6. Findings

1. **All session failures are ACK-leg failures.** REQUEST and RESPONSE are
   never lost in any run (0 of 102); the ACK leg fails 48/48/49 times.
   Session success: baseline 52.9 %, A 52.9 %, B 52.0 %.
2. **The v4 mechanisms fired heavily and worked - for the broadcasts.**
   Re-evaluation ran 75-105k checks with 18-25k changes per run,
   pre-emption checked ~56k announced resources in A/B; CAM PDR
   0.951 -> 0.965, INTENT PDR 0.943 -> 0.980, INTENT collision rate
   0.052 -> 0.017. But they recovered only **3 of 48** failed sessions:
   the negotiation bottleneck is not contention.
3. **Root cause: half-duplex self-deafness at the cooperator.** For
   41-44 of the ~47 failed ACKs the cooperator has *no reception row at
   all* (its radio never attempted the ACK), and 36-41 of those have the
   cooperator transmitting inside the ACK window - it is still on air
   with the blind copies of its own RESPONSE. The trace protocol sends
   the ACK only **20 ms** after the RESPONSE (`ack_latency = 0.02 s` in
   the study's Monitor), shorter than the RESPONSE's blind-retransmission
   span (up to 32 slots = 16 ms at numerology 1) plus turnaround.
   22 of the failed ACKs were decoded by other vehicles: the RSU link
   itself is healthy. The same ~34 sessions fail in every run - the
   failure is structural, invisible to scheduler mechanisms.
4. **Consequence for the MCM study**: the lossless analytic model (and
   its BLER sweep) treated the ACK like any other leg; a real Mode 2
   stack exposes the 20 ms gap as a protocol flaw. Fixes, in order of
   fidelity to the rules doc: raise `ack_latency` to >= 50 ms (still
   inside the 100-200 ms negotiation band), or disable blind
   retransmissions on RESPONSE, or both - then regenerate the trace and
   replay.
5. **RCS (run C) wins on both session metrics.** Session success
   **67.6 %** (vs 52.9 / 52.9 / 52.0 %) and mean negotiation time
   **160.6 ms** with only **14.4 ms** of air latency (vs ~271 ms /
   ~122 ms for the Mode 2 runs). Two causes: (a) contention access
   fires in the next 10 ms frame - median per-leg latency 2 ms versus
   ~50 ms for Mode 2's sensing + 40 ms control-period pipeline; (b) one
   transmission per packet leaves the cooperator's radio free when the
   ACK arrives 20 ms after its single-slot RESPONSE, so half the
   half-duplex deafness disappears (ACK legs lost 48 -> 23). The price:
   a lost copy has no blind retransmission to fall back on - a new tail
   of contention losses appears (RESPONSE 11, ACK 23 legs) and the
   negotiation classes' per-pair PDR drops a few points (response
   1.000 -> 0.939). Net for this traffic: RCS trades ~3 points of
   per-copy PDR for -110 ms of session latency and +15 sessions.""")

md("""## 7. Reading against the analytic study

The MCS-Smart-Intersection notebooks modelled the negotiation as surviving
a per-TB loss probability: session success stayed >= 99 % for BLER <= 13.5 %
(K = 3, 4 critical legs). The Mode 2 replay shows the real channel is not
well described by one BLER number: the 40 ms sidelink control period adds
~50 ms to every leg (chain: ~+120-130 ms), and the losses concentrate in
collisions at the intended receiver. The goodput and resource-demand
estimates of the study remain the supply-side reference; the session
metrics here are the demand-side reality check.""")

md("""## 8. Ten-seed statistical validation (campaign)

Sections 1-7 rest on **one** trace (d0.3, SUMO seed 1, ns-3 seed 1). To
check that the ranking of the schedulers is not a seed artefact, the
campaign replays **ten SUMO seeds** (1-10) of the same intersection and
density under the five scheduler configs, each replay paired with the
ns-3 RNG seed equal to the SUMO seed:

| config | meaning |
|---|---|
| `base` | plain Mode 2 (dynamic selection for event classes) |
| `allsps` | SB-SPS everywhere + re-evaluation + preemption + priority-aware sensing |
| `persps` | SB-SPS for cam/intent/execution, dynamic for the negotiation classes |
| `rcs` | Repeated Contention Scheduling, uniform PMF |
| `rcsrel` | RCS + **round-relax priority-aware PMF**: fully skewed towards the priority's target subcarrier on contention round 1, blending smoothly to uniform on the last round (new `NrV2XRcsContention::RoundRelax`) |

Each run produced `session_metrics.csv` with the same join as section 5
(102 negotiation sessions per seed). Numbers below are mean +/- std over
the ten seeds, with the individual seeds overlaid.""")

code("""import glob

# ---- load every campaign run (only runs whose .done marker exists) ----
rows = []
for path in sorted(glob.glob('results/camp/*_s*/session_metrics.csv')):
    run_dir = os.path.dirname(path)
    if not os.path.exists(os.path.join(run_dir, '.done')):
        continue
    cfg, seed = os.path.basename(run_dir).rsplit('_s', 1)
    df = pd.read_csv(path)
    ok = df[df.success == 1]
    rows.append({
        'config': cfg, 'seed': int(seed),
        'sessions': len(df),
        'req_lost': int((1 - df.req_ok).sum()),
        'resp_lost': int((1 - df.resp_ok).sum()),
        'ack_lost': int((1 - df.ack_ok).sum()),
        'success_rate_%': 100 * df.success.mean(),
        'negotiation_time_ms': 1000 * ok.negotiation_time_s.mean(),
        'air_latency_ms': 1000 * ok.air_latency_s.mean(),
    })
per_run = pd.DataFrame(rows)
cfg_order = ['base', 'allsps', 'persps', 'rcs', 'rcsrel']
cfg_label = {'base': 'Mode 2 baseline', 'allsps': 'All SB-SPS',
             'persps': 'Periodic SB-SPS', 'rcs': 'RCS (uniform PMF)',
             'rcsrel': 'RCS + round-relax PMF'}
per_run['config'] = pd.Categorical(per_run['config'], cfg_order, ordered=True)
per_run = per_run.sort_values(['config', 'seed'])
display(per_run.groupby('config', observed=True).agg(
    seeds=('seed', 'count'),
    sessions=('sessions', 'mean'),
    success_mean=('success_rate_%', 'mean'),
    success_std=('success_rate_%', 'std'),
    neg_time_mean_ms=('negotiation_time_ms', 'mean'),
    neg_time_std_ms=('negotiation_time_ms', 'std'),
    air_ms=('air_latency_ms', 'mean'),
    req_lost=('req_lost', 'mean'),
    resp_lost=('resp_lost', 'mean'),
    ack_lost=('ack_lost', 'mean'),
).round({'success_mean': 1, 'success_std': 1, 'neg_time_mean_ms': 1,
         'neg_time_std_ms': 1, 'air_ms': 1, 'req_lost': 1, 'resp_lost': 1,
         'ack_lost': 1}))""")

code("""# ---- session success rate and negotiation time, mean +/- std over seeds ----
fig, axes = plt.subplots(1, 2, figsize=(13, 4.6))
grouped = per_run.groupby('config', observed=True)
x = np.arange(len(cfg_order))

for ax, col, err, ylabel, title in [
    (axes[0], 'success_rate_%', 'success_std', 'Session success rate (%)',
     'Negotiation sessions completed per 300 s run'),
    (axes[1], 'negotiation_time_ms', 'neg_time_std_ms',
     'Mean negotiation time of successful sessions (ms)',
     'Time from REQUEST emission to decoded ACK'),
]:
    mean = grouped[col].mean().values
    std = grouped[col].std().values
    ax.bar(x, mean, yerr=std, capsize=4, color='#4c72b0', alpha=0.85,
           edgecolor='black', linewidth=0.6)
    for xi, cfg in enumerate(cfg_order):        # individual seeds as dots
        seeds = per_run[per_run.config == cfg]
        ax.scatter([xi] * len(seeds), seeds[col], s=14, color='black',
                   alpha=0.55, zorder=3, label='individual seed' if xi == 0 else None)
    ax.set_xticks(x)
    ax.set_xticklabels([cfg_label[c] for c in cfg_order], rotation=12, ha='right')
    ax.set_ylabel(ylabel)
    ax.set_title(title)
    ax.grid(axis='y', alpha=0.3)
axes[0].axhline(52.9, color='gray', ls='--', lw=0.8)
axes[0].text(0.02, 54, 'single-seed reference (52.9 %)', fontsize=8, color='gray')
fig.tight_layout()
plt.show()

print('air latency per config (mean over seeds, ms):')
print(grouped['air_latency_ms'].mean().round(1).to_string())""")

code("""# ---- paired view: same seed across configs ----
fig, ax = plt.subplots(figsize=(9.5, 4.6))
for seed, grp in per_run.groupby('seed'):
    grp = grp.sort_values('config')
    ax.plot(grp['config'].cat.codes, grp['negotiation_time_ms'],
            color='gray', alpha=0.28, lw=0.9, marker='.', ms=4)
mean = per_run.groupby('config', observed=True)['negotiation_time_ms'].mean()
ax.plot(range(len(cfg_order)), mean.values, color='#c44e52', lw=2.4,
        marker='o', ms=7, label='mean over 10 seeds')
ax.set_xticks(range(len(cfg_order)))
ax.set_xticklabels([cfg_label[c] for c in cfg_order], rotation=12, ha='right')
ax.set_ylabel('Mean negotiation time of successful sessions (ms)')
ax.set_title('Paired seeds: each grey line is one SUMO/ns-3 seed replayed under all configs')
ax.grid(axis='y', alpha=0.3)
ax.legend()
fig.tight_layout()
plt.show()""")

code("""# ---- why rcsrel == rcs across seeds: the contention pool never saturates ----
rows = []
for cfg in ('rcs', 'rcsrel'):
    for s in range(1, 11):
        log = 'results/camp/%s_s%d/RcsContentionLog.txt' % (cfg, s)
        df = pd.read_csv(log, header=None,
                         names=['frame', 'time_s', 'contenders', 'winners',
                                'scs_used', 'collided_sc'])
        rows.append({'config': cfg, 'seed': s,
                     'frames': len(df),
                     'contenders': int(df.contenders.sum()),
                     'winners': int(df.winners.sum()),
                     'eliminated': int((df.contenders - df.winners).sum()),
                     'scs_used_max': int(df.scs_used.max())})
contention = pd.DataFrame(rows)
summary = contention.groupby('config').agg(
    contenders=('contenders', 'sum'), winners=('winners', 'sum'),
    eliminations=('eliminated', 'sum'), frames=('frames', 'sum'))
summary['contenders_per_frame'] = (summary.contenders / summary.frames).round(2)
display(summary)

a = pd.read_csv('results/camp/rcs_s5/RcsContentionLog.txt', header=None)
b = pd.read_csv('results/camp/rcsrel_s5/RcsContentionLog.txt', header=None)
d = (a[3] != b[3]) | (a[4] != b[4])
print('contention frames that differ between the two PMFs (seed 5 only):')
print('  frame, time_s, contenders, winners, scs_used, collided_sc')
print('  rcs      :', a[d].values.tolist())
print('  rcsrel   :', b[d].values.tolist())""")

md("""## 9. Ten-seed findings

1. **The single-seed conclusions survive the seed sweep.** Mode 2 sits at
   **52.4 +/- 5.2 %** session success and **271.6 +/- 9.6 ms** negotiation
   time, and neither SB-SPS variant separates from it (51.3 +/- 3.0 % /
   51.1 +/- 3.5 %): the half-duplex ACK deafness is structural, exactly as
   section 5 diagnosed on one seed. RCS holds its advantage on all ten
   seeds: **67.2 +/- 5.2 %** success, **158.8 +/- 1.8 ms** negotiation
   time, **13.8 ms** air latency - +14.8 points of success and -113 ms
   with a 10x tighter seed-to-seed spread on the negotiation time.
2. **The round-relax PMF is statistically indistinguishable from uniform
   RCS at this operating point** (67.2 % / 158.8 ms / 13.8 ms - identical
   means). Nine of the ten seeds are byte-identical; only seed 5 differs,
   by 8 session rows.
3. **Why: the contention pool never saturates at d = 0.3.** Each 10-ms
   RCS frame offers 90 data SCs (18 data slots x 5 subchannels), while the
   mean demand is ~5.0 contenders needing ~1-3 SCs each (~10 SCs). RCS
   re-draws every contender's pick in every round and the transmission
   positions depend only on the *ranks* of the final round's picks - and
   on the final round the relaxed PMF is exactly uniform (skew = 0),
   consuming the same RNG stream. Early-round differences can only
   propagate through eliminations, and the campaign saw **one elimination
   in 2.53 million contention events** (seed 5: 38 contenders, the last
   one crossed the 90-SC budget under the skewed round-0 picks and
   re-contended in the next frame).
4. **The relaxation itself is verified at the pick level** (M = 4 probe,
   trace d0.3_s1): with priority-aware + round-relax the round-0 picks of
   four p5 contenders were 1,2,2,3 - clustered towards the p5 target
   (p-1)/7 - versus 0,1,2,3 under the uniform PMF, relaxing to the
   identical uniform mapping by the last round.
5. **Where the PMF would matter**: saturated groups - higher vehicle
   density (more contenders per frame), fewer subcarriers per frame
   (smaller M, tighter ScPerFrame), or larger grants. At d = 0.3 the
   contention is a formality, so no PMF - uniform, skewed, or relaxed -
   can influence the outcome.""")



def main() -> int:
    nb = nbformat.v4.new_notebook(cells=[nbformat.from_dict(c) for c in cells])
    nb.metadata["kernelspec"] = {"display_name": "Python 3", "language": "python", "name": "python3"}
    nb.metadata["language_info"] = {"name": "python"}
    nbformat.write(nb, PATH)
    print("written", PATH)

    if "--execute" in sys.argv:
        nb = nbformat.read(PATH, as_version=4)
        client = NotebookClient(nb, timeout=3600, kernel_name="python3",
                                resources={"metadata": {"path": REPO}})
        client.execute()
        nbformat.write(nb, PATH)
        print("executed", PATH)
    return 0


if __name__ == "__main__":
    sys.exit(main())
