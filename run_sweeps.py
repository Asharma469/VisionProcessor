#!/usr/bin/env python3
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys


OPPS = (
    ("opp1_burst", "800MHz", "1.00V"),
    ("opp2_nominal", "600MHz", "0.90V"),
    ("opp3_low_power", "400MHz", "0.75V"),
    ("opp4_standby", "200MHz", "0.65V"),
)
THREAD_COUNTS = (1, 2, 4)
PROFILES = ("egress", "static", "mixed")


def compile_benchmark(binary: Path) -> None:
    subprocess.run(
        [
            "gcc",
            "-O2",
            "-pthread",
            "-fopenmp",
            "frame_process_bench.c",
            "bmp_writer.c",
            "-o",
            str(binary),
            "-lm",
        ],
        cwd=Path(__file__).resolve().parent,
        check=True,
    )


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Execute the Phase 3 gem5 thread, voltage, and workload sweep"
    )
    parser.add_argument(
        "--gem5",
        default=os.environ.get("GEM5"),
        help="Path to gem5.opt (or set GEM5)",
    )
    parser.add_argument("--script", default="ifpu_system.py")
    parser.add_argument("--binary", default="frame_process")
    parser.add_argument("--results", default="phase3_results")
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--frames", type=int, default=5)
    parser.add_argument("--repeats", type=int, default=2)
    parser.add_argument(
        "--no-resume",
        action="store_true",
        help="Re-run simulations even if stats.txt already exists",
    )
    args = parser.parse_args()

    root = Path(__file__).resolve().parent
    script = (root / args.script).resolve()
    binary = (root / args.binary).resolve()
    results = (root / args.results).resolve()
    gem5 = args.gem5

    if not args.dry_run:
        if not gem5:
            parser.error("--gem5 is required unless --dry-run is used")
        gem5_path = shutil.which(gem5) or (gem5 if Path(gem5).is_file() else None)
        if gem5_path is None:
            parser.error("gem5 executable not found: {}".format(gem5))
        compile_benchmark(binary)

    print(
        "Phase 3 sweep: {} threads x {} OPPs x {} profiles = {} runs".format(
            len(THREAD_COUNTS),
            len(OPPS),
            len(PROFILES),
            len(THREAD_COUNTS) * len(OPPS) * len(PROFILES),
        )
    )

    for threads in THREAD_COUNTS:
        for opp_name, clock, voltage in OPPS:
            for profile in PROFILES:
                run_name = "{}_{}t_{}".format(opp_name, threads, profile)
                output_dir = results / run_name

                metadata_path = output_dir / "run_metadata.json"
                resume_metadata = None
                if metadata_path.is_file():
                    resume_metadata = json.loads(
                        metadata_path.read_text(encoding="utf-8")
                    )
                is_matching_run = (
                    (output_dir / "stats.txt").is_file()
                    and resume_metadata is not None
                    and resume_metadata.get("threads") == threads
                    and resume_metadata.get("opp") == opp_name
                    and resume_metadata.get("clock") == clock
                    and resume_metadata.get("voltage") == voltage
                    and resume_metadata.get("profile") == profile
                    and resume_metadata.get("frames") == args.frames
                    and resume_metadata.get("repeats") == args.repeats
                    and resume_metadata.get("implementation") == "openmp"
                )

                if not args.no_resume and is_matching_run:
                    print("Skipping completed run: {}".format(run_name))
                    continue

                command = [
                    gem5 or "<gem5.opt>",
                    "-d",
                    str(output_dir),
                    str(script),
                    "--cmd={}".format(binary),
                    "--num-cpus={}".format(threads),
                    "--threads={}".format(threads),
                    "--profile={}".format(profile),
                    "--frames={}".format(args.frames),
                    "--repeats={}".format(args.repeats),
                    "--cpu-clock={}".format(clock),
                    "--cpu-voltage={}".format(voltage),
                ]
                print(" ".join(command))

                if args.dry_run:
                    continue

                output_dir.mkdir(parents=True, exist_ok=True)
                metadata = {
                    "threads": threads,
                    "opp": opp_name,
                    "clock": clock,
                    "voltage": voltage,
                    "profile": profile,
                    "frames": args.frames,
                    "repeats": args.repeats,
                    "implementation": "openmp",
                }
                (output_dir / "run_metadata.json").write_text(
                    json.dumps(metadata, indent=2),
                    encoding="utf-8",
                )
                subprocess.run(command, check=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
