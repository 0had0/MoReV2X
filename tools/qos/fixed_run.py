"""Prepare one run of a QOS sweep (trace and flows) and print its command line, one argument
per line. tools/fingerprint.sh uses it to hash a fixed sweep_smoke run:

  python3 tools/qos/fixed_run.py scenarios/qos/sweep_smoke.yaml <run id> <folder>

The run writes its logs to <folder>/runs/<run id>/logs/.
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sweep  # noqa: E402


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("config")
    parser.add_argument("run_id")
    parser.add_argument("out")
    args = parser.parse_args()
    config = sweep.load_config(args.config)
    runs = [r for r in sweep.expand(config) if r["id"] == args.run_id]
    if not runs:
        sys.exit("no run %s in %s" % (args.run_id, args.config))
    run = runs[0]
    folder = os.path.join(args.out, "runs", run["id"])
    os.makedirs(folder, exist_ok=True)
    trace = sweep.ensure_trace(config, args.out, run)
    flows = sweep.ensure_flows(config, args.out, run)
    for argument in sweep.command_line(config, run, trace, flows, folder):
        print(argument)


if __name__ == "__main__":
    main()
