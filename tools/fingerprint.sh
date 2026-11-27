#!/usr/bin/env bash
# Prints a hash of the Mode 2 logs of fixed runs: three HIGHWAY, two URBAN and one QOS run of
# scenarios/qos/sweep_smoke.yaml. Use it to show that a change leaves default behaviour
# identical: run before and after, then compare the output (T-FP-1).
# Rows are sorted because the order of ReceivedLog.txt varies between runs of one binary:
# receivers flush in pointer order. The content does not vary.
#   tools/fingerprint.sh            all runs
#   tools/fingerprint.sh highway    only the HIGHWAY runs (also: urban, qos)
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
root="$PWD"
# shellcheck disable=SC1091
source .env
only="${1:-all}"
workdir="$(mktemp -d)"
trap 'rm -rf "$workdir"' EXIT
cd "$workdir"
hash_logs () {
  # SSPSlog: the 23 columns it had before the priority column was appended
  (cut -d, -f1-23 "$1"/SSPSlog.txt; cat "$1"/ReceivedLog.txt "$1"/phyDebugShort.txt) | sort | shasum -a 256 | cut -c1-16
}
run () {
  local program="$1" name="$2"; shift 2
  rm -rf results
  "$MOREV2X_BUILD/scratch/$program" "$@" > /dev/null 2>&1
  printf '%-12s %s\n' "$name" "$(hash_logs results/*)"
}
if [ "$only" = all ] || [ "$only" = highway ]; then
  run HIGHWAY sps --Vehicles=30 --simTime=5 --mcs=13 --seed=3 --Periodic
  run HIGHWAY retx_reeval --Vehicles=30 --simTime=5 --mcs=13 --seed=3 --Periodic --ReTx --ReEvaluation
  run HIGHWAY aperiodic --Vehicles=30 --simTime=5 --mcs=13 --seed=3 --Aperiodic
fi
if [ "$only" = all ] || [ "$only" = urban ]; then
  run URBAN urban_sps --Vehicles=40 --simTime=3 --mcs=13 --seed=2 --Periodic
  run URBAN urban_aper --Vehicles=40 --simTime=3 --mcs=13 --seed=2 --Aperiodic --ReEvaluation
fi
if [ "$only" = all ] || [ "$only" = qos ]; then
  # One fixed run of the smoke sweep: six classes, re-evaluation and pre-emption on
  qos_run=highway_platoon_low_baseline_default_reeval_preempt_s1
  qos_line=()
  while IFS= read -r argument; do qos_line+=("$argument"); done \
    < <(python3 "$root/tools/qos/fixed_run.py" "$root/scenarios/qos/sweep_smoke.yaml" "$qos_run" "$workdir/qos")
  (cd "$workdir/qos/runs/$qos_run" && "${qos_line[@]}" > /dev/null 2>&1)
  logs="$workdir/qos/runs/$qos_run/logs"
  printf '%-12s %s\n' qos_smoke "$( (hash_logs "$logs"; sort "$logs"/AppTxLog.txt | shasum -a 256) | shasum -a 256 | cut -c1-16)"
fi
