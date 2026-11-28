#!/usr/bin/env bash
# Progress of the MCM replay campaign, single runs and the commit gate.
#
#   tools/mcm/monitor.sh          one snapshot
#   tools/mcm/monitor.sh -l       self-refreshing, exits when everything is done
set -u
cd "$(git rev-parse --show-toplevel)"

gate_status () {
  if pgrep -f "tools/gate\.sh" > /dev/null 2>&1; then
    local newest
    newest=$(ls -t build/gate/*.log 2>/dev/null | head -1)
    local step="-"
    case "$newest" in
      *build.log) step="build (1/3)" ;;
      *ns3-tests.log) step="ns-3 test suites (2/3)" ;;
      *scenario-tests.log) step="scenario tests (3/3)" ;;
    esac
    printf "  gate    : RUNNING  step=%s\n" "$step"
  elif [ -f .gate-stamp ]; then
    if [ "$(cat .gate-stamp)" = "$(git write-tree 2>/dev/null)" ]; then
      printf "  gate    : PASSED for the current tree\n"
    else
      printf "  gate    : idle (last pass was for a different tree)\n"
    fi
  else
    printf "  gate    : not run\n"
  fi
}

run_status () {                  # $1 = results dir, $2 = label
  local dir=$1 label=$2
  if ! pgrep -f -- "--out=$dir" > /dev/null 2>&1; then
    if [ -f "$dir/AppTxLog.txt" ]; then
      printf "  %-8s: DONE  %6s packets replayed\n" \
        "$label" "$(wc -l < "$dir/AppTxLog.txt" | tr -d ' ')"
    else
      printf "  %-8s: NOT RUNNING, no output yet\n" "$label"
    fi
    return
  fi
  local t pct
  t=$(tail -1 "$dir/ReceivedLog.txt" 2>/dev/null | cut -d, -f1)
  t=${t:-0}
  pct=$(awk -v t="$t" 'BEGIN{printf "%.0f", 100*t/300}')
  printf "  %-8s: running  t=%5s / 300 s  (%3s %%)\n" "$label" "$t" "$pct"
}

campaign_status () {             # $1 = results root, $2 = label
  local root=$1 label=$2 total=50 done=0 running
  [ -d "$root" ] || return 0
  for cfg in base allsps persps rcs rcsrel; do
    local cfg_done=0
    for s in 1 2 3 4 5 6 7 8 9 10; do
      [ -f "${root}/${cfg}_s${s}/.done" ] && cfg_done=$((cfg_done+1))
    done
    done=$((done+cfg_done))
    printf "  %-7s : %2d / 10 seeds done\n" "$cfg" "$cfg_done"
  done
  running=$(pgrep -f "MCM --trace=traces/mcm_" 2>/dev/null | wc -l | tr -d ' ')
  if pgrep -f "tools/mcm/run_campaign.py" > /dev/null 2>&1; then
    printf "  driver  : RUNNING  (%s replay(s) active)\n" "$running"
  else
    printf "  driver  : not running  (%s replay(s) active)\n" "$running"
  fi
  printf "  TOTAL   : %d / %d runs done\n" "$done" "$total"
  if [ -f "${root}/campaign.log" ]; then
    printf "  last log: %s\n" "$(tail -1 "${root}/campaign.log")"
  fi
}

render () {
  echo "MCM adapter status  $(date '+%H:%M:%S')"
  echo "-------------------------------------------------"
  echo "campaign 1 (d0.3, 20 MHz, 10-RB subchannels):"
  campaign_status results/camp "d0.3"
  echo "-------------------------------------------------"
  echo "campaign 2 (d0.6, 10 MHz, 12-RB subchannels, keep_newest=1):"
  campaign_status results/camp_d0.6_bw10 "d0.6"
  echo "-------------------------------------------------"
  echo "campaign 3 (d0.6, 10 MHz, queue mode: keep_newest=0 for PQI 23, PDB 100 ms):"
  campaign_status results/camp_d0.6_bw10_kn0 "d0.6 kn0"
  echo "-------------------------------------------------"
  echo "single-seed reference runs (d0.3_s1):"
  run_status results/mcm/           "baseline"
  run_status results/mcmA_allsps/   "run A"
  run_status results/mcmB_periodicsps/ "run B"
  run_status results/mcmR_rcs/      "RCS"
  gate_status
  echo "-------------------------------------------------"
  echo "when a run is DONE: python3 tools/mcm/session_metrics.py \\"
  echo "    --trace traces/mcm_d0.3_s1 --results <results dir>"
}

if [ "${1:-}" = "-l" ]; then
  while true; do
    clear
    render
    if ! pgrep -f "tools/gate\.sh" > /dev/null 2>&1 \
       && ! pgrep -f "tools/mcm/run_campaign.py" > /dev/null 2>&1; then
      echo "all jobs finished."
      break
    fi
    sleep 30
  done
else
  render
fi
