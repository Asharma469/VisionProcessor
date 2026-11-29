import os
import re
import sys


def parse_stats(results_dir):
    if not os.path.isdir(results_dir):
        print(f"Results directory not found: {results_dir}")
        return

    print(
        f"{'OPP':<18} | {'Threads':<8} | {'Profile':<8} | "
        f"{'simTicks':<15} | {'IPC':<10} | {'Speedup':<9}"
    )
    print("=" * 78)

    baselines = {}
    ipc_totals = {}

    for entry in sorted(os.listdir(results_dir)):
        run_dir = os.path.join(results_dir, entry)
        stats_file = os.path.join(run_dir, "stats.txt")

        if not os.path.isfile(stats_file):
            continue

        opp_match = re.search(r"(opp\d+_[a-z_]+)_", entry)
        threads_match = re.search(r"_(\d+)t_", entry)
        profile_match = re.search(r"_(egress|static|mixed)$", entry)

        opp = opp_match.group(1) if opp_match else "unknown"
        threads = threads_match.group(1) if threads_match else "unknown"
        profile = profile_match.group(1) if profile_match else "unknown"

        sim_ticks = None
        sim_seconds = None
        sim_insts = None
        ipc = None
        aggregate_ipc = 0.0

        with open(stats_file, "r") as f:
            for line in f:
                parts = line.split()
                if len(parts) < 2:
                    continue

                if parts[0] == "simTicks":
                    sim_ticks = int(float(parts[1]))
                elif parts[0] == "simSeconds":
                    sim_seconds = float(parts[1])
                elif parts[0] == "simInsts":
                    sim_insts = int(float(parts[1]))
                elif parts[0] in ("system.cpu.ipc", "system.cpu0.ipc"):
                    ipc = float(parts[1])
                elif re.match(r"^system\.cpu\d+\.ipc$", parts[0]):
                    aggregate_ipc += float(parts[1])

        if aggregate_ipc > 0.0:
            ipc = aggregate_ipc

        key = (opp, profile)
        if threads == "1" and sim_ticks:
            baselines[key] = sim_ticks

        speedup = (
            (baselines[key] / sim_ticks)
            if (key in baselines and sim_ticks)
            else 1.0
        )

        print(
            f"{opp:<18} | {threads:<8} | {profile:<8} | "
            f"{sim_ticks or 0:<15} | {ipc or 0.0:<10.4f} | "
            f"{speedup:<9.2f}x"
        )


if __name__ == "__main__":
    res_dir = sys.argv[1] if len(sys.argv) > 1 else "phase3_results"
    parse_stats(res_dir)
