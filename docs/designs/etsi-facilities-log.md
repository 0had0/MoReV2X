# ETSI facilities: stage log

One report per stage of `docs/designs/etsi-facilities.md` section 7. Each stage ends with its
own tests, T-FP-1 (and T-DET-1 from S3 on), this report and one commit.

## S0: baseline, empty module, ITS skeleton, flow-bearers (2026-11-27)

Done when: build passes; T-FP-1 equal before/after. **Result: passed.**

### Work
- Branch `feature/etsi-facilities` (from develop 77ab3a1 plus the design commit 61c43c7;
  the branch differs from develop only in `docs/designs/`, so the baseline below is develop's).
- `tools/fingerprint.sh` extended: the three HIGHWAY runs unchanged, plus two URBAN runs
  (SPS; aperiodic with re-evaluation) and one fixed QOS run of `scenarios/qos/sweep_smoke.yaml`
  (`highway_platoon_low_baseline_default_reeval_preempt_s1`: 6 classes, 37 nodes, 4 s).
  The QOS hash also covers `AppTxLog.txt`. Optional argument `highway|urban|qos` runs one group.
- `tools/qos/fixed_run.py`: prepares the trace and flows of one sweep run with `sweep.py`'s own
  functions and prints its command line, so the QOS fingerprint runs exactly what the sweep runs.
- Baseline recorded in `tests/baselines/fingerprint.txt`; T-FP-1 added to
  `tests/test_integration.py` (class `Fingerprint`), so the gate checks it from now on.
- `src/facilities`: module with the dependencies of section 3.1, confirmed against
  `src/MoReV2X/wscript` (`MoReV2X`) and `src/traci/wscript` (`traci`). Content: `model/optional.h`
  (C++11 `Optional<T>`), `helper/facilities-helper.{h,cc}` (skeleton: stream base only),
  `test/facilities-test-suite.cc` (suite `facilities`, 2 cases), `NOTICE`.
  Adding a module needs a reconfigure; the recorded line was used unchanged:
  `./waf configure --disable-python --enable-examples --enable-tests --build-profile=optimized --out=build/optimized`
  (CXXFLAGS in the cache identical before and after).
- `scratch/ITS.cc`: parses and checks every option of section 4.9 with its default, prints
  them, and aborts with a clear message on `--Facilities=1`. Links the facilities module and
  `common/flow-bearers`.
- `scratch/common/flow-bearers.{h,cc}`, namespace `ns3::flowbearers`, no static objects:
  `MakeBearer` (group 225.0.<subnet>.<k+1>, port, L2 id), `RegisterRris` (PushNewRRIValue on
  every UE), `Activate` (TFT, ActivateSidelinkBearer, UDP sink). QOS calls them at the same
  points as before, so objects are created in the same order. QOS now includes a `common/`
  header, so waf also links `v2x-scenario.cc` into it (and `flow-bearers.cc` into HIGHWAY and
  URBAN); T-FP-1 shows this changes nothing.
- Licenses (section 10) recorded in `src/facilities/NOTICE`; no code copied yet.

### Tests
| Test | Result |
|---|---|
| build (`./waf build`, optimized) | pass |
| `./test.py --nowaf -s facilities` | 1 of 1 suites passed |
| `ITS` defaults / `--Facilities=1` / `--Planner=bogus` | prints options, exit 0 / aborts with message / aborts with the allowed values |
| T-FP-1 baseline (two runs on develop's tree) | identical to each other |
| T-FP-1 after S0 | identical to the baseline, all 6 lines |
| `tools/gate.sh` (build, ns-3 suites, scenario tests incl. T-FP-1) | must pass for the commit (pre-commit hook) |

Fingerprints (develop 77ab3a1 and after S0):
```
sps          c0e7dfd8d39b95dd
retx_reeval  cf741e915889f609
aperiodic    a54b514454938f21
urban_sps    6040e15a1194a061
urban_aper   35bc25a33266175f
qos_smoke    1773b20924654887
```

### Findings and decisions for Hadi
1. **No license on TianzhenLi/Intelligent-Intersection.** No LICENSE file, nothing detected by
   GitHub, nothing in the README. By section 10 nothing is copied from it. Needed at S7, so
   S1-S6 are not blocked. Options: ask the author for a license, or build the unsignalized
   4-way junction ourselves with SUMO tools (netgenerate/netedit) and only describe the
   repository's layout.
2. VaN3Twin is GPL-2.0 (compatible); the FORESEE SUMO files have no license of their own and
   fall under it. Reference commit master `be08085` (2026-11-23).
3. N1 asks for a debug-profile build (asserts live). The tree is configured `optimized`
   (`.env` uses `build/optimized`, and the fingerprints are taken there). S0 adds almost no
   code with asserts, so the debug build is left for S1, where real logic starts. It needs a
   reconfigure to debug and back, about two full builds.
4. Facilities bearers will use 225.0.1.k (QOS uses 225.0.0.k). L2 ids of the facilities
   bearers are not in the design; the ITS skeleton prints 101 + k as a placeholder, to be
   fixed in S2b with `bearers.yaml`.
