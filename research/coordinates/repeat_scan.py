"""Compile, check and repeat the one-thread scans on a chosen Linux CPU."""

import argparse
import csv
import io
import subprocess
import sys
import tempfile
from pathlib import Path


def counters(names):
    samples = {}
    for line in Path("/proc/stat").read_text().splitlines():
        key, *values = line.split()
        if key in names:
            ticks = list(map(int, values[:8]))
            samples[key] = sum(ticks), ticks[3] + ticks[4]
    return samples


def busy(before, after):
    total = after[0] - before[0]
    return round(100 * (1 - (after[1] - before[1]) / total), 1) if total else ""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cpu", type=int)
    parser.add_argument("sibling", type=int, help="logical CPU sharing the benchmark core")
    parser.add_argument("--compilers", nargs="+", default=["g++", "clang++"])
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--passes", type=int, default=31)
    args = parser.parse_args()
    pinned = ["taskset", "-c", str(args.cpu)]
    names = ["cpu", f"cpu{args.sibling}", f"cpu{args.cpu}"]
    if len(set(names)) != 3 or len(counters(names)) != 3:
        parser.error("Choose two distinct logical CPUs from the same core")
    src = Path(__file__).resolve().parent
    flags = ["-std=c++20", "-O3", "-march=native", "-ffp-contract=off"]
    writer = csv.writer(sys.stdout, lineterminator="\n")
    header = ["series", "compiler", "seed", "host_busy_pct", "sibling_busy_pct",
              f"cpu{args.cpu}_busy_pct"]
    with tempfile.TemporaryDirectory() as scratch:
        binaries = {}
        for i, compiler in enumerate(args.compilers):
            for program in ("scan_check", "scan_bench"):
                binary = Path(scratch) / f"{i}-{program}"
                subprocess.run([*pinned, compiler, *flags, f"{program}.cpp", "-o", binary],
                               cwd=src, check=True)
                if program == "scan_check":
                    subprocess.run([*pinned, binary], stdout=sys.stderr, check=True)
                else:
                    binaries[compiler] = binary
        for i in range(args.runs):
            for compiler in args.compilers[::(-1 if i % 2 else 1)]:
                seed = 8746 + i
                start = counters(names)
                text = subprocess.check_output(
                    [*pinned, binaries[compiler], str(args.passes), str(seed)], text=True)
                end = counters(names)
                activity = [busy(start[k], end[k]) for k in names]
                labels, *rows = csv.reader(io.StringIO(text))
                if header:
                    writer.writerow(header + labels)
                    header = None
                for row in rows:
                    writer.writerow(["control", compiler, seed, *activity, *row])
                sys.stdout.flush()


if __name__ == "__main__":
    main()
