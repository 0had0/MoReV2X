# Design: ETSI facilities layer for MoReV2X (LDM, monitoring, planners, CAM/MCM)

Status: APPROVED by Hadi, 2026-11-27 (goldfish reviews 1-3 resolved; no segmentation, fixed TB budget from a reference pool; no CPMs).
Brief: `concepts_brief.md` (agreed direction, section 3b).
Repo: `~/Documents/MoReV2X-hadih`. Branch: `feature/etsi-facilities` from `develop` (77ab3a1).
No RLC segmentation (dropped 2026-11-27): every facilities message is sized to
fit the largest TB of one slot (section 4.3a), so nothing is segmented or
dropped as `oversize`.
Ported logic: DriveX-devs/VaN3Twin master of 2026-11-23, `src/automotive/model/...` (section 10).

## 1. Summary

New ns-3 module `src/facilities` giving each MoReV2X UE an ETSI-like facilities
layer: CA and MC basic services, a Local Dynamic Map (LDM), an LDM monitor,
and maneuver planners (FORESEE for the highway, a new intersection planner).
Messages are C++11 structs; their on-air size comes from a size model
calibrated once against VaN3Twin's ASN.1 (UPER). Messages enter the existing
MoReV2X path (UDP socket -> TFT -> one sidelink bearer and Mode 2 process per
flow), so the MAC sees real sizes, timing and priority per message.

Changes below the facilities layer: only a read-only CBR accessor in
`NrV2XUePhy` (for rule R7). No MAC/RLC change.

Out of scope: CPMs and perception (sensor model), DCC (deferred), ASN.1 code, GeoNetworking routing, RCS (stays on
`feature/rcs-*`), ns-3 migration.

## 2. Requirements

| ID | Requirement | Test |
|---|---|---|
| F1 | CAMs with EN 302 637-2 triggers (100 ms check; delta position > 4 m, speed > 0.5 m/s, heading > 4 deg; 100 ms to 1 s; N_GenCam = 3; LF container every 500 ms; path history), port of VaN3Twin `caBasicService.cc:489-583, 762` | T-CAM-1..4 |
| F2 | Removed 2026-11-27: no CPMs in this branch (Hadi) | - |
| F10 | TB budget: max payload per message computed at start from the run's radio config; CAM and MCM checked against it at start | T-TB-1..3 |
| F3 | MCMs with VaN3Twin `mcData.h` content (reused as-is where possible, incl. its trajectory and ForeseeIndication structs) and the 10 McmType values (section 4.4) | T-MCM-1..2 |
| F4 | LDM per station, port of `LDM.*`: insert/update, lookup, getAllCVs, getAllPOs, rangeSelect, expiry > 1 s every 0.5 s, path history, plus planned trajectory | T-LDM-1..3 |
| F5 | LDM monitor CSV every 100 ms (section 4.6) | T-MON-1 |
| F6 | `ManeuverPlanner` interface; `ForeseePlanner`; `IntersectionPlanner` (rules R1-R8, decentralized and centralized-RSU) | T-PLN-1..6 |
| F7 | Every generated facilities message logged (`fac_tx.csv`) = open-loop trace | T-LOG-1 |
| F8 | Negotiation sessions logged with outcome taxonomy (section 4.8) and negotiation time | T-PLN-4 |
| F9 | R7 bystander rate cut using per-UE CBR from a PHY accessor | T-R7-1 |
| N1 | `-std=gnu++11` and all other flags of `.env` (incl. `-ffp-contract=off`); builds with `source .env && ./waf` on macOS arm64, debug profile (asserts live) | build |
| N2 | With `--Facilities=0` (default), HIGHWAY, URBAN and QOS give hashes identical to `develop` (section 8) | T-FP-1 |
| N3 | Two runs with same `--seed` and options give byte-identical `fac_*.csv`, `negotiation.csv`, `ldm_monitor.csv` | T-DET-1 (from S3 on) |
| N4 | 100 vehicles, 60 s simulated, facilities on (CAM+MCM, monitor every 10th station): runtime <= 2.0x facilities off = pass; 2-3x = warn, record; > 3x = fail | T-PERF-1 |

## 3. Architecture

```
 SUMO (live TraCI | replay trace.csv + roles.csv)
        |                         \
  StationRegistry  <---- onEnter/onLeave (node recycling)
        |
  VehicleDataProvider (VdpTraci | VdpMobility)      GroundTruth (snapshot every 100 ms)
        |                                                   |
  +-----+------------------ per station --------------------+------+
  | CaBasicService                                McBasicService   |
  |        \              |                        /     ^         |
  |         ------->     LDM   <------------------       |         |
  |                       |  \                           |         |
  |                 LdmMonitor  ManeuverPlanner ---------+         |
  |                             (Foresee | Intersection)           |
  |                       FacilitiesTransport  <-- CBR (PHY accessor, R7)
  +----------------------------|-----------------------------------+
        one UDP socket per bearer -> group 225.0.1.k:port
        NrV2XTag (PPPP, PDB, TrafficType, Prsvp, Cresel, sizes) -> TFT -> RLC UM -> Mode 2 MAC
```

Ownership: one `FacilitiesStack` object per node (aggregated to the Node) owns
the services, LDM, monitor, planner and transport of that node. Planners send
only through `McBasicService`. The `MessageStore` is one per simulation,
owned by `FacilitiesHelper`.

### 3.1 Module layout (`src/facilities`)

| Path | Content |
|---|---|
| `model/facilities-stack.{h,cc}` | per-node owner; `Reset()` on recycle |
| `model/station-registry.{h,cc}` | node id <-> station id <-> SUMO id |
| `model/vehicle-data-provider.{h,cc}` | interface; `VdpTraci`, `VdpMobility` |
| `model/ground-truth.{h,cc}` | snapshot of all active stations per 100 ms |
| `model/optional.h` | C++11 `Optional<T>` (port of VaN3Twin `OptionalDataItem`) |
| `model/its-messages.h`, `model/mc-data.h` | `ItsPduHeader`, `CamData`; `McmData` from VaN3Twin `mcData.h` |
| `model/message-size-model.{h,cc}` | size per message from content; coefficients from CSV |
| `model/message-store.{h,cc}` | content side channel keyed by PacketId |
| `model/facilities-transport.{h,cc}` | bearers, sockets, tag filling, rx dispatch, R7 |
| `model/ca-basic-service.{h,cc}` | F1 |
| `model/mc-basic-service.{h,cc}` | F3, Intent rule R2 |
| `model/ldm.{h,cc}`, `model/ldm-utils.h`, `model/path-history.{h,cc}` | F4 |
| `model/ldm-monitor.{h,cc}` | F5 |
| `model/maneuver-planner.h`, `model/negotiation-log.{h,cc}` | F6 interface, F8 |
| `model/foresee-planner.{h,cc}`, `model/vehicle-actuator.{h,cc}` | FORESEE port; actuator TraCI or no-op |
| `model/intersection-planner.{h,cc}`, `model/conflict-map.{h,cc}` | intersection rules |
| `helper/facilities-helper.{h,cc}` | install from options, `AssignStreams` |
| `test/facilities-test-suite.cc` | unit tests (section 8) |
| `wscript` | `module = bld.create_ns3_module('facilities', ['core', 'network', 'internet', 'mobility', 'MoReV2X', 'traci'])` (S0 confirms these module names from `src/MoReV2X/wscript` and `src/traci/wscript`) |

Scratch: `scratch/ITS.cc`; bearer setup extracted from QOS into
`scratch/common/flow-bearers.{h,cc}` in namespace `ns3::flowbearers`, with no
static objects. Note: waf links every `scratch/common/*.cc` into a program that
includes a common header (`wscript:641-661`); QOS must keep its exact order of
creating random variables, bearers, sinks and apps (`QOS.cc:604-640, 228-229`)
because MoReV2X assigns no RNG streams.

Tools: `tools/facilities/calibrate_sizes.py`, `tools/facilities/net_conflicts.py`,
`tools/facilities/metrics.py`. Scenarios: `scenarios/facilities/`.

## 4. Components

### 4.0 Interface sketches (C++11; units SI, angles degrees clockwise from north as in ETSI, positions in the ns-3 frame in m)

```cpp
template <typename T> class Optional { public: bool IsAvailable() const; const T& Get() const; void Set(const T&); void Clear(); };

struct VehicleState {
  Vector2D pos; double speed; double headingDeg; double accelLong;
  Optional<int> laneIndex; Optional<std::string> roadId; Optional<std::string> movementId;
  double length; double width; uint32_t stationType; Optional<double> desiredSpeed;
};
class VehicleDataProvider : public Object {
 public: virtual VehicleState GetState () = 0;          // cached per simulation step
         virtual bool HasLaneInfo () const = 0; };

struct RxMeta { Time rxTime; uint32_t txStation; uint64_t packetId; std::string bearer;
                double distance; Time genTime; };

class MessageSizeModel {
 public: static MessageSizeModel Load (std::string csvPath);
         uint32_t UperBytes (const CamData&) const;
         uint32_t UperBytes (const McmData&) const;
         static const uint32_t kGnBtpBytes = 44; };      // basic 4 + common 8 + SHB 28 + BTP 4

class MessageStore {                                     // one per simulation
 public: void Put (uint64_t packetId, Ptr<const ItsMessage> msg);  // purge after 2 s
         Ptr<const ItsMessage> Get (uint64_t packetId) const; };

class FacilitiesTransport : public Object {
 public: uint64_t Send (const std::string &bearer, Ptr<const ItsMessage> msg, uint32_t uperBytes);
         void SetRxCallback (Callback<void, Ptr<const ItsMessage>, const RxMeta&> cb);
         double GetCbr () const; };                     // from NrV2XUePhy accessor

class ManeuverPlanner : public Object {
 public: virtual void Start () = 0; virtual void Stop () = 0; virtual void Reset () = 0;
         virtual void OnMcm (const McmData &m, const RxMeta &meta) = 0;
         virtual void OnLdmUpdate (uint32_t stationId) = 0; };
```

### 4.1 StationRegistry
- A fresh station id on every `onEnter` (monotonic counter from 10000);
  RSUs get fixed ids 1-999. A recycled node never keeps its previous id.
- `onLeave` (helper fires it at the last row + 2 eps; the node stays parked
  0.2 s): `FacilitiesStack::Reset()` cancels timers, clears the LDM, aborts
  sessions (section 4.8), unbinds sockets' rx dispatch.
- Replay: station identity from `roles.csv` `sumo_id`; a node is active from
  its first to its last row of `trace.csv`.
- RSUs: static nodes created by `ITS.cc` from `scenarios/facilities/<s>/rsus.csv`
  (id, x, y); in both live and replay; excluded from GroundTruth vehicle sets,
  included in LDM monitor only if listed in `--LdmMonitorStations`.

### 4.2 VehicleDataProvider and GroundTruth
- `VdpTraci`: TraCI through `SumoMobilityHelper::GetTraciClient` (null in
  replay), cached once per simulation step.
- `VdpMobility`: the replay reader keeps only time and position
  (`sumo-mobility-helper.cc:218-226`), so `VdpMobility` reads `trace.csv`
  itself for speed and the optional extra columns `heading,lane,edge,movement`;
  heading and acceleration from finite differences if absent.
- Planners that need lanes/movements (`ForeseePlanner`, `IntersectionPlanner`)
  check `HasLaneInfo()` at Start and abort the run with a clear message if false.
  `tools/qos/make_traces.py` gets an option to write the extra columns.
- `GroundTruth`: one pass per 100 ms over all active stations; the monitor uses only it.

### 4.3 Messages, size model, message store
- `CamData` mirrors the CAM basic, high-frequency and low-frequency containers
  used by VaN3Twin, plus `desiredSpeed` (VaN3Twin passes it in a
  `DesiredSpeedTag`, `caBasicService.cc:319, 383`; FORESEE needs it).
- `McmData`: VaN3Twin `mcData.h` (basic, advice, response, acknowledgment,
  termination containers; trajectory; ForeseeIndication).
- Calibration (S2a): `calibrate_sizes.py` uses Python `asn1tools` (UPER) on
  VaN3Twin ASN.1: CAM v2 and CDD from `src/automotive/model/ASN1/asn1-v2/`
  and `MCM.asn` (bundles its CDD). S2a first checks that asn1tools parses both; if not, the failing module is named in the stage
  report and Hadi decides. It encodes a grid of synthetic messages, fits
  `bytes = base + sum(optional parts) + n_items * per_item` per message type /
  McmType / container, and writes `size_model.csv` and residuals.
  Pass: max |residual| <= 2 B or <= 3 %.
- Sizes along the path (fixes review 3 finding 2):
  - UDP payload built by the transport = UPER + 44 - 28 bytes (GN+BTP 44 B;
    the 28 B of UDP/IP added by the socket stand in for part of GN+BTP).
  - Tag `PacketSize` = payload + 35, as QOS does (`QOS.cc:283, 312-313`).
  - Tag `ReservationSize` per bearer from `bearers.yaml`, same convention (+35).
- Payload bytes are a real buffer (not `Create<Packet>(size)`); the key used
  by receivers is the tag's `PacketId` (it travels in the byte tag to the MAC
  and SCI). Transport test T-TRN-2 checks it at the receiving socket.
- With `KeepOnlyNewestSdu` off, RLC may bundle queued SDUs in one TB and the
  SCI carries only the first SDU's PacketId (`ue-mac.cc:2956`,
  `rlc-um.cc:1252`). The transport logs bundling (`fac_tx.csv` column
  `bundled_with`) so `fac_rx` joins stay correct.

### 4.3a TB budget (replaces segmentation)

- At start, `FacilitiesHelper` computes the largest TB of one slot for the run:
  `maxTb = NrV2XAmc::GetSlMaxTbSize(mcs, nsubCHsize, bwRbs)`, the exact call
  and arguments of the MAC's oversize check (`ue-mac.cc:2542`:
  `GetSlMaxTbSize(m_slGrantMcs, m_nsubCHsize, m_BW_RBs)`), read from the same
  attributes (the number of subchannels follows from `bwRbs / nsubCHsize`; an `NrV2XAmc`
  object built by the helper; read-only, no MAC change). Example: QOS radio
  config (20 MHz, mu = 2, 2 x 12 RB, MCS 14) gives 672 B.
- Budgets along the path (same conventions as 4.3; MAC check is
  `txQueueSize + 2 <= maxTb`, `ue-mac.cc:2542`):
  - max UDP payload = `maxTb - 35` (637 B in the example; matches QOS notebook 10)
  - max UPER bytes per facilities message = `maxTb - 35 - (44 - 28)` = `maxTb - 51` (621 B in the example)
- Reference pool: message content must not depend on the pool of the run
  (the MAC study varies the pool). The budget is therefore computed for a
  fixed reference configuration, the smallest pool and lowest MCS the study
  will test, given by `--RefPoolSubchannels`, `--RefSubchannelSize`,
  `--RefMcs`, `--RefBandwidthMHz`, `--RefNumerology` (defaults: 2 x 10 RB,
  MCS 14, 20 MHz, mu = 1 -> maxTb 544 B, UPER budget 493 B), computed as
  `refMaxTb = GetSlMaxTbSize(RefMcs, RefSubchannelSize, RefPoolSubchannels * RefSubchannelSize)`
  (bandwidth and numerology only set the channel the pool sits in and are
  checked to hold the pool). Every run uses this same budget, whatever its own pool.
- Fixed MCM content: `--McmTrajPoints` (one value for all runs and all MCM
  types that carry a trajectory) and `--McmMaxAdvices` are set so that the
  largest MCM of every type fits the reference budget. Default: the largest
  trajectory length that fits, computed once from `size_model.csv` and the
  reference budget, then frozen in `scenarios/facilities/mcm_content.yaml`
  (changing it is a deliberate config change, never automatic per run).
  Expected order of magnitude: about 30 planned-trajectory points fit 493 B
  (Molina-Masegosa 2023 report 329 B for 30 points); MCMs carrying planned and
  desired trajectories (608 B there) do not, so the intersection planner
  sends only one trajectory per MCM (advised trajectory in Request, own planned
  trajectory in Intent/Response).
- Start-up checks (both abort with the message type and size):
  1. the largest CAM (LF container, full path history) and the largest MCM of
     each type with the frozen content fit the reference budget;
  2. the reference budget is not larger than the run's own budget (a run whose
     pool or MCM is smaller than the reference would drop messages as
     `oversize`).
- Security: no ETSI security header is modelled; adding one later costs about
  100 B or more per message and requires recomputing the frozen content.
- Measurement note: a large MCM can occupy all subchannels of a slot in the
  smallest pools; this is real behaviour, reported through the MAC logs
  (subchannels per TB), not hidden.
- Reference values from MoReV2X `GetSlMaxTbSize` (default AMC: 2 PSCCH
  symbols, DMRS {2,4}, no PSFCH): 20 MHz at mu = 1 = 51 RBs, max TB at MCS 14
  between 1153 B (20 RB subchannels) and 1569 B (10 RB); pool of N x 10 RB at
  MCS 14: N=1 217 B, N=2 544 B, N=3 896 B, N=5 1569 B.
- Bundling: on bearers with `KeepOnlyNewestSdu` off, RLC may concatenate
  queued SDUs (LTE behaviour) and exceed `maxTb`; the transport therefore never
  queues a new SDU on such a bearer while the sum of queued SDUs + new SDU + 2 B
  per extra SDU would exceed `maxTb - 35`: it holds it in a facilities-side FIFO
  until the bearer drains (logged as `held_ms`). Expected rare (MCMs are small).

### 4.4 Bearers and tag fields

Priority of a negotiation/execution message = the session's priority (set by
the initiator), not the sender's. Every bearer uses TrafficType 0x01
(aperiodic) because CAM intervals vary and the MAC asserts on latency
reselections of periodic traffic (`ue-mac.cc:2457-2465, 2619`). SPS vs dynamic
is chosen per packet by `ReselectionCounter` (SPS: 10000; dynamic: 1;
`ue-mac.cc:1462-1479`), with `DynamicScheduling=false` on the UE as in QOS.
`Prsvp` is never 0 (assert `ue-mac.cc:1455`); PDB <= Prsvp (`QOS.cc:166`);
every Prsvp used is registered with `PushNewRRIValue`.

| Bearer | McmType ids / message | PPPP | Cresel | Prsvp (ms) | PDB (ms) | KeepOnlyNewestSdu |
|---|---|---|---|---|---|---|
| cam | CAM | 5 | 10000 (SPS) | 100 | 100 | on |
| mcm-intent | 0 intent | 5 | 1 (dynamic) | 100 | 100 | on |
| mcm-neg-high | 1 request, 2 response, 8 offer, 9 acknowledgment, 3 reservation (high-priority session) | 2 | 1 | 100 | 50 | off |
| mcm-neg-low | same ids, low/medium session | 3 | 1 | 100 | 50 | off |
| mcm-exec-high | 7 executionStatus (high session) | 3 | 1 | 100 | 100 | off |
| mcm-exec-low | 7 executionStatus (low/medium session) | 4 | 1 | 100 | 100 | off |
| mcm-end | 4 termination, 5 cancellationRequest | 3 | 1 | 100 | 100 | off |
| mcm-emergency | 6 emergencyManoeuvreReservation | 1 | 1 | 100 | 50 | off |

8 bearers; the RRC allows TX LCIDs 1-10 (`nist-lte-ue-rrc.cc:350, 363`).
`ITS.cc` aborts if a configuration needs more than 10. QOS's cap of 8
(`QOS.cc:171`) is not used by `ITS.cc`.

- `KeepOnlyNewestSdu` is already a per-object RLC attribute read per SDU
  (`rlc-um.cc:76-82, 111`). The transport sets it after bearer activation
  (QOS activates at 0.001 s, `QOS.cc:615`): RRC attribute
  `SidelinkConfiguration` -> `LteUeRrcSl::GetSidelinkRadioBearer(group)` ->
  `m_rlc->SetAttribute("KeepOnlyNewestSdu", ...)`. No MoReV2X change.
- PDB values are provisional (open decision O1).

### 4.5 Basic services
- CA: port of VaN3Twin generation logic; on reception inserts into the LDM
  (`caBasicService.cc:437`).
- MC: `Send(McmData)` (port of `generateAndEncodeMCM`), rx dispatch to the
  planner. Intent generation (TODO in VaN3Twin) implements R2 when
  `--McmIntent=1`; else Intents only on planner request.

### 4.6 LDM and LdmMonitor
- Port of `LDM.*` using simulator time only (VaN3Twin uses `CLOCK_REALTIME`,
  `LDM.cc:49, 280`), no `shared_mutex`, no polygon drawing, no boost.
- Added field `plannedTrajectory` (VaN3Twin `mcData.h` trajectory type),
  updated from Intent MCMs.
- `ldm_monitor.csv` columns: `time_s, station, card` (entries in the LDM),
  `n_cv` (connected vehicles), `mean_age_ms` (now - generation time of the
  last CAM per entry), `mean_dist_m`, `max_dist_m`, `completeness_r` (fraction
  of GroundTruth vehicles within R present in the LDM; R = `--MonitorRange`,
  default 150 m), `mean_pos_err_m`. Perceived-object columns of VaN3Twin are
  not written (no CPMs).

### 4.7 Planners

`ForeseePlanner`: port of `foresee.*`. C++11 rewrites (structured bindings at
`foresee.cc:248`), removed includes (`phy-entity.h`, ASN.1 `DeclineReason`,
`ForeseeIndication`, `caBasicService_v1.h`) replaced by `McmData` fields;
`std::mt19937` (`:354`) and the 1-5 ms send jitter replaced by ns-3 streams.
Its TraCI calls on other vehicles (`getIDList`, `getSpeed`, `:424, 983`) are
kept (they exist in `sumo-TraCIAPI.h:521-771`). Live only. Scenario:
VaN3Twin `src/automotive/examples/sumo_files_v2v_foresee/` copied to
`scenarios/facilities/foresee_highway/` (section 10).

`IntersectionPlanner`, rule by rule:

| Rule | Implemented in | Parameters (default) | Stage | Test |
|---|---|---|---|---|
| R1 CAM | CaBasicService | ETSI values (F1) | S3 | T-CAM-1..4 |
| R2 Intent | McBasicService | Tcheck 100 ms, Tmin 100 ms, Tmax 1 s, DBT 1.5 m; Risk off (TTR 3 s) | S6 | T-MCM-2 |
| R3 Trigger | IntersectionPlanner | occupancy overlap: predicted min distance < 5 m along both planned trajectories; horizon: trigger when time to conflict zone <= 3.8 s; order: priority first, then right-before-left, then FCFS by arrival; Request carries the advised trajectory for the yielding vehicle | S7 | T-PLN-1 |
| R4 Negotiation | IntersectionPlanner | Request repeated every 100 ms until a Response arrives or 1 s after trigger; receiver answers at once (accept or decline); a vehicle already in a session declines (busy); cannot comply -> Response(decline) + Offer with own trajectory; mutual simultaneous Requests: lower station id keeps the initiator role | S7 | T-PLN-2 |
| R5 Execution | IntersectionPlanner | executionStatus every 100 ms for high-priority sessions, R2 timing otherwise; execution timeout = intended finish + 3 s | S7 | T-PLN-3 |
| R6 End | IntersectionPlanner | termination at clearing the conflict zone; cancellationRequest at once when the plan cannot be held | S7 | T-PLN-3 |
| R7 Bystanders | FacilitiesTransport | on hearing a negotiation MCM it is not part of, a station in regular intent sharing cuts its Intent rate to 1 Hz for U(0.1,0.5) s at CBR 50-65 %, U(0.5,1.0) s above 65 % (MCM-only channel); U(0.5,1.5)/U(1.0,2.0) s and CAM also cut to 1 Hz with CAMs on the channel | S8 | T-R7-1 |
| R8 Priority | bearer table 4.4 | PPPP 1-6 | S2b | T-TRN-1 |

- Decentralized mode: Molina-Masegosa 2024 state machine (Intent sharing ->
  HV/RV negotiation -> execution); initiator = the vehicle that must yield
  under right-before-left and wants to pass first, unless a higher-priority
  (e.g. emergency) vehicle is involved, which always initiates.
- Centralized mode: one RSU (from `rsus.csv`) runs R3 on its LDM and sends
  one Request per conflict group. Conflict group = connected component of the
  graph whose edges are pairs of vehicles satisfying R3 at the same RSU
  evaluation (every 100 ms). Vehicles respond to the RSU; the RSU confirms.
- Conflict map: `net_conflicts.py` (sumolib) reads the SUMO net and writes
  `conflicts.csv` (`movement_a, movement_b, conflict_x, conflict_y`) from
  junction foes; movement id = `<from_edge>-><to_edge>`.
- `--PlannerActuation=0` (open loop): decisions logged, messages sent, no
  vehicle control. `=1`: TraCI actuation (live only).
- Scenario: unsignalized 4-way junction from TianzhenLi/Intelligent-Intersection,
  traffic lights removed (priority or right-before-left junction), only after
  the license check (section 10). S7 checks SUMO alone runs collision-free.

R7 needs per-UE CBR: add `double NrV2XUePhy::GetLastCbr () const` returning the
last value computed by `UnimoreEvaluateCBR` for that UE, and compute it for
every UE (today only between `CbrMinX` and `CbrMaxX`, `ue-phy.cc:864`) when
the new attribute `CbrForAllUes` is true (default false, so N2 holds). The
accessor draws no random numbers.

### 4.8 Logs (all under `results/<run>/facilities/`)

| File | Columns | Join key |
|---|---|---|
| `fac_tx.csv` | `t_s, station, bearer, msg, mcm_type, pppp, uper_bytes, payload_bytes, session_id, seq, peer, packet_id, bundled_with, held_ms` | `packet_id` = `NrV2XTag` PacketId -> `ReceivedLog.txt` |
| `fac_rx.csv` | `t_s, rx_station, tx_station, packet_id, msg, latency_ms` | `packet_id` |
| `ldm_monitor.csv` | section 4.6 | `time_s, station` |
| `negotiation.csv` | `session_id, mode, priority, initiator, peers, t_trigger_s, t_first_request_s, t_last_accept_s, t_end_s, outcome, n_neg_msgs` | `session_id` |
| `planner_events.csv` | `t_s, station, planner, event, session_id, detail` | `t_s, station` |

- Negotiation time = `t_last_accept_s - t_first_request_s` (Maksimovski 2024);
  empty when no accept.
- Outcomes: SC; UN1 no Request received before timeout; UN2 no Response
  received; UN3 no Confirmation received; UN4 peer busy as HV; UN5 peer busy as
  RV; UN6 initiator acted without coordination; UE1 not completed before
  execution timeout; UE2 different maneuver executed; plus `LEFT` (a
  participant left the simulation; the other side records `LEFT` too). `LEFT`
  is an explicit extension of the taxonomy and is reported separately.
- `gen.csv` for the MAC study = `fac_tx.csv` with columns
  `t_s -> t, station -> sender, msg/mcm_type -> msg_type, pppp, payload_bytes -> size, session_id, seq, peer`
  (`tools/facilities/metrics.py --export-gen`).

### 4.9 Command-line options (`ITS.cc`)

| Option | Default | Values |
|---|---|---|
| `--Facilities` | 0 | 0, 1 |
| `--Cam` | 1 | 0, 1 |
| `--Mcm` | 0 | 0, 1 |
| `--McmIntent` | 0 | 0, 1 |
| `--Planner` | none | none, foresee, intersection |
| `--PlannerMode` | decentralized | decentralized, centralized |
| `--PlannerActuation` | 0 | 0, 1 |
| `--R7` | 0 | 0, 1 (sets `CbrForAllUes`) |
| `--LdmMonitor` | 0 | 0, 1 |
| `--LdmMonitorStations` | every10 | all, every10, list of ids |
| `--MonitorRange` | 150 | m |
| `--SizeModel` | `scenarios/facilities/size_model.csv` | path |
| `--Bearers` | `scenarios/facilities/bearers.yaml` | path |
| `--FacStreamBase` | 100000 | int |
| `--RefPoolSubchannels` | 2 | int |
| `--RefSubchannelSize` | 10 | RBs |
| `--RefMcs` | 14 | 0-27 |
| `--RefBandwidthMHz` | 20 | MHz |
| `--RefNumerology` | 1 | 0, 1, 2 |
| `--McmContent` | `scenarios/facilities/mcm_content.yaml` | path (frozen trajectory points, max advices) |
| `--Scenario` | none | foresee_highway, intersection |

### 4.10 File schemas (one example each)

`bearers.yaml`
```yaml
- name: mcm-neg-high
  group: 225.0.1.4
  port: 8104
  pppp: 2
  pdb_ms: 50
  prsvp_ms: 100
  cresel: 1
  reservation_bytes: 400   # on-air payload; +35 added like QOS
  keep_newest: false
  messages: [mcm:1, mcm:2, mcm:8, mcm:9, mcm:3]
  session_priority: high
```
`size_model.csv`: `msg,part,coef_bytes` e.g. `cam,base,48` / `cam,per_path_point,6`
/ `mcm:1,per_traj_point,9`; header row comment `# calibrated <date> from <files>; max_residual_bytes=<x>`.
`conflicts.csv`: `movement_a,movement_b,conflict_x,conflict_y`.
`trace.csv` extra columns: `time,node_id,x,y,speed[,heading,lane,edge,movement]`.
`rsus.csv`: `id,x,y`.

## 5. Determinism
- Every random draw in the module comes from an ns-3 `RandomVariableStream`
  assigned by `FacilitiesHelper::AssignStreams(--FacStreamBase)`.
- MoReV2X assigns no streams (known trap); enabling facilities changes MAC
  draws through the extra packets anyway, so N3 compares runs with identical
  options only.
- T-DET-1 runs from S3 on in `tests/test_integration.py`.

## 6. Performance
- GroundTruth once per 100 ms; VDP cached per step; size model O(1); no encoding.
- T-PERF-1 measured at S3 and S9 (N4). If it fails, monitor sampling is reduced first.

## 7. Implementation plan (for Claude Code)

Each stage: implement, run its tests and the regression set (T-FP-1 always,
T-DET-1 from S3), write a short stage report in `docs/designs/etsi-facilities-log.md`,
commit. Do not start a stage before the previous one passes.

| Stage | Work | Done when |
|---|---|---|
| S0 | Branch; record HIGHWAY/URBAN fingerprints and a QOS hash (fixed `sweep_smoke` run) on `develop`; empty module; `ITS.cc` skeleton; extract `flow-bearers` from QOS | build passes; T-FP-1 equal before/after |
| S1 | StationRegistry, VDP (both backends), GroundTruth, `make_traces.py` extra columns | T-REG-1 (recycle gives fresh id, Reset called), T-VDP-1 (replay heading/speed), T-VDP-2 (live cache) |
| S2a | Structs, `calibrate_sizes.py`, `size_model.csv`, MessageSizeModel | asn1tools parses the 3 modules; residuals within bound; T-SIZE-1 |
| S2b | MessageStore, FacilitiesTransport, bearers.yaml, per-RLC KeepOnlyNewestSdu | T-TRN-1 (each bearer's PPPP and sizes in ReceivedLog), T-TRN-2 (PacketId key at rx socket), T-TRN-3 (bundling logged) |
| S3 | CA service, LDM, LdmMonitor | T-CAM-1..4, T-LDM-1..3, T-MON-1, T-DET-1, T-PERF-1 recorded |
| S4 | TB budget (4.3a): reference budget from `NrV2XAmc`, frozen MCM content (`mcm_content.yaml`), start-up checks, bundling hold | T-TB-1 (`maxTb` equals the MAC's value for 1, 2 and 5 subchannels; 544 B for the default reference), T-TB-2 (an MCM content that exceeds the reference budget, and a run pool smaller than the reference, both abort with a clear message), T-TB-3 (no `oversize` in ReceivedLog in a dense CAM+MCM run at the reference pool), T-TB-4 (MCM sizes identical across runs with different pools) |
| S5 | (removed: CPM) | - |
| S6 | MC service, Intent rule R2, negotiation log | T-MCM-1 (two-node Request/Response/ack sequence), T-MCM-2 (R2 timing) |
| S7 | IntersectionPlanner decentralized, conflict map, scenario, open-loop trace | T-PLN-1..4; SUMO-only run collision-free; `--export-gen` works |
| S8 | Centralized RSU mode; PHY CBR accessor; R7 | T-PLN-5 (one Request per conflict group), T-R7-1, T-FP-1 still equal with `--R7=0` |
| S9 | ForeseePlanner, highway scenario (live) | T-PLN-6: negotiations complete, outcomes logged, lane changes executed in SUMO; qualitative check only (no VaN3Twin reference) |
| S10 | Determinism, perf, docs | T-DET-1, T-PERF-1 final; notebook `docs/notebooks/20_facilities.ipynb` |

## 8. Tests

Unit (`src/facilities/test`): T-REG-1, T-VDP-1/2, T-SIZE-1 (model vs
calibration samples), T-CAM-1 static vehicle 1 Hz, T-CAM-2 constant speed
triggers by distance, T-CAM-3 turning triggers by heading, T-CAM-4 LF every
500 ms and interval switching between 100 ms and 1 s (no MAC assert),
T-LDM-1 insert/update, T-LDM-2 expiry at 1 s, T-LDM-3 reset on recycle,
T-MON-1 columns and completeness on a fixed layout, T-MCM-2 R2 DBT/Tmax, T-PLN-1 trigger
geometry and horizon, T-PLN-2 busy decline and simultaneous Requests,
T-PLN-3 execution/termination/cancellation timers, T-PLN-4 outcome codes incl.
`LEFT` (station leaves mid-session), T-R7-1 rate cut windows, MessageStore TTL
and missing key.

Integration (`tests/test_integration.py`): T-FP-1 (HIGHWAY, URBAN fingerprints
via `tools/fingerprint.sh` extended to URBAN, plus QOS smoke hash), T-TRN-1..3,
T-MCM-1, T-PLN-5, T-PLN-6, T-DET-1, T-PERF-1.

## 9. Risks
1. Variable CAM sizes on SPS trigger size reselections; ReservationSize
   per bearer may need tuning (watch `trigger` column in ReceivedLog).
2. (removed with CPMs)
3. Dynamic MCM transmissions announce nothing and are invisible to sensing
   (MoReV2X behaviour).
4. Junction conversion changes SUMO right-of-way behaviour (checked in S7).
5. PHY accessor with `CbrForAllUes` costs runtime; measured in S8.

## 10. Provenance and licenses
- Ported files keep the original copyright headers and add "Ported from
  VaN3Twin <path> at <commit>" lines; `src/facilities/NOTICE` lists every
  source path and commit.
- S0 records the licenses of VaN3Twin, TianzhenLi/Intelligent-Intersection and
  the FORESEE SUMO files in `NOTICE`. A source whose license is missing or
  incompatible with GPLv2 is not copied: the stage stops and Hadi decides.

## 11. Open decisions (defaults used until Hadi changes them)
- O1 PDB per bearer (table 4.4 values).
- O2 Size-model pass bound (2 B or 3 %).
- O3 `--MonitorRange` 150 m.
- O4 R3 horizon 3.8 s and 5 m overlap (from highway merging literature).
- O5 Tie-break for simultaneous Requests: lower station id initiates.
- O6 Intent MCMs keep `KeepOnlyNewestSdu` on.
- O7 N4 thresholds 2x / 3x.
