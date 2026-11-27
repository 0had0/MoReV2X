# MCM smart-intersection traces (NR sidelink Mode 2)

Replays a coordinated unsignalized-intersection run of the
[MCS-Smart-Intersection](../../) SUMO study on the MoReV2X NR-V2X Mode 2
stack. The study's `Observer.py`/`Monitor.py` apply the MCM generation rules
R1-R8 and an **RSU-coordinated** negotiation (centralized: the RSU detects
conflicts from its LDM, requests, and advises a speed; see the MCS repo's
rules doc). This pipeline replays that run message-for-message in ns-3, so
the losses the study modeled analytically (TB loss, retransmissions, PDB
violation) become emergent Mode 2 behavior: sensing, half-duplex, blocking,
blind retransmissions, priority-aware pre-emption.

## Pipeline

```
MCS-Smart-Intersection                      MoReV2X
----------------------                      -------
run_simulation.py --fcd                     tools/mcm/make_traces.py
  -> fcd.xml + messages.jsonl        --->     -> trace.csv        mobility (0.1 s grid)
    (coordinated run, rules R1-R8)             -> roles.csv        car | rsu
                                               -> traffic.csv      one row per logged message
                                               -> mcm_flows.csv    MCM classes (22 columns)
                                               -> buildings.csv    corner blocks (urban channel)
                                               -> meta.json
                                               -> sumo/            sumo-gui replay

build/optimized/scratch/MCM --trace=<trace folder> --simTime=300 [--Urban=1]
```

## The MCM classes

One sidelink multicast group per class (own logical channel and Mode 2
process per UE, like QOS):

| flow | class | PPPP | PDB | RRI | scheduling | blind retx |
|---|---|---|---|---|---|---|
| 0 | CAM | 5 | 100 ms | 100 ms | sps | 0 |
| 1 | INTENT | 5 | 100 ms | 100 ms | dynamic | 0 |
| 2 | EXECUTION_STATUS | 4 | 100 ms | 100 ms | sps | 0 |
| 3 | REQUEST | 3 | 100 ms | 100 ms | dynamic | 2 (K = 3) |
| 4 | RESPONSE | 3 | 100 ms | 100 ms | dynamic | 2 |
| 5 | ACKNOWLEDGMENT | 3 | 100 ms | 100 ms | dynamic | 2 |
| 6 | TERMINATION | 3 | 500 ms | 500 ms | dynamic | 2 |
| 7 | CANCELLATION | 3 | 500 ms | 500 ms | dynamic | 2 |

The blind retransmissions match the study's BLER sweep: K = 3 attempts for
the negotiation classes, none for the periodic broadcasts (a lost periodic
instance is replaced by the next one; a lost negotiation message is
retransmitted).

The RSU is node `V` (after the V vehicles): static at the junction, one
sidelink radio like any UE. It carries the REQUEST/ACKNOWLEDGMENT legs; the
vehicles carry CAM/INTENT/EXECUTION_STATUS/RESPONSE/TERMINATION.

## Pool configuration

`MCM` defaults mirror the study pool: numerology 1 (30 kHz), 20 MHz
(51 RBs), 10-RB subchannels, MCS 14, one TB per message. MoReV2X's own
stack accounting applies (35 B UDP/IP/PDCP/RLC on top of the application
bytes, its own TBS table), so the on-air numbers differ slightly from the
study's analytic ETSI-stack model (GN 40 + BTP 4 + RLC 2 + MAC 4 B); both
are recorded in `simREADME.txt` of their respective runs.

## Outputs

`results/mcm/` next to the usual MoReV2X logs has:
`AppTxLog.txt` (one row per replayed packet, with flow, priority, PDB),
`FlowMap.txt`, `NodeMap.txt`, plus the MoReV2X MAC/PHY logs
(`SSPSlog`, `ReservationsLog`, `MacDropLog`, `ReceivedLog` for PRR/PDB,
`CBR_OutputFile`).

## Cross-check against the study

The traffic replay is exact: the first-31 s smoke test emitted 5,859
packets, equal to the 5,859 messages logged in that window. The study's
resource/goodput notebooks (`MCS-Smart-Intersection/notebooks/`) remain the
analytic reference; `ReceivedLog.txt` gives the same PRR/PDB view from the
Mode 2 simulation.
