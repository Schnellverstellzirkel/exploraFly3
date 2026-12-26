"""Pool visibility errors across regions using sample counts from the CPU oracle."""
from collections import defaultdict
from math import sqrt
from pathlib import Path
import sys


def parse(file):
    results = {}
    current = None
    for line in Path(file).read_text().splitlines():
        if line.endswith("vs angular reference"):
            current = line.split()[0]
            results[current] = {}
        elif current is not None:
            words = line.split()
            results[current][words[0]] = int(words[1]), float(words[5])
    return results


def main(files):
    totals = defaultdict(lambda: [0, 0.0])
    names = ("land", "incident", "air", "water", "offshore")
    print("mode", *names)
    for file in files:
        print(file)
        for label, results in parse(file).items():
            print(label, *(f"{results[key][1]:.6f}" for key in names))
            for key, (n, rms) in results.items():
                total = totals[label, key]
                total[0] += n
                total[1] += n * rms * rms
    print("Pooled RMS by sample count")
    for label in sorted({label for label, _ in totals}):
        samples = [totals[label, key] for key in names]
        print(label, *(f"{sqrt(ss / n):.6f} ({n})" for n, ss in samples))


if __name__ == "__main__":
    main(sys.argv[1:])
