"""Compare complete per-tick CPU state traces from the private compiler matrix."""

from pathlib import Path
import math
import struct
import sys


names = ("x y z vx vy vz w qx qy qz rx ry rz alpha beta speed load power "
         "rotor path separation thrust rpm lever windX windY windZ stickPitch "
         "stickRoll stickYaw ratePitch rateRoll rateYaw boost boostRate brake "
         "brakeRate actuatorPitch actuatorRoll actuatorYaw actuatorBoost "
         "actuatorBrake cruise level").split()
row = struct.Struct("=" + "d" * len(names))


def compare(first, second):
    a, b = map(Path.read_bytes, (first, second))
    if len(a) != len(b) or len(a) == 0 or len(a) % row.size:
        raise ValueError(f"{first} and {second} have incompatible trace lengths")
    if a == b:
        print(f"{first.parent.name} / {second.parent.name} agree bit for bit at "
              f"{len(a) // row.size} ticks")
        return
    peaks = [0.] * len(names)
    mismatch = 0
    for i, (x, y) in enumerate(zip(row.iter_unpack(a), row.iter_unpack(b))):
        if row.pack(*x) != row.pack(*y):
            if not mismatch:
                print(f"First bit difference at tick {i} between {first} and {second}")
            mismatch += 1
        for j, (u, v) in enumerate(zip(x, y)):
            if not math.isfinite(u) or not math.isfinite(v):
                raise ValueError("Non-finite state")
            peaks[j] = max(peaks[j], abs(u - v))
    print(f"{mismatch} different ticks, absolute maxima")
    print(" ".join(f"{name}={error:.5g}" for name, error in zip(names, peaks) if error))
    raise SystemExit(1)


if __name__ == "__main__":
    for candidate in sys.argv[2:]:
        compare(Path(sys.argv[1]), Path(candidate))
