"""Reproduce the 96-bit equal-height bound and one block layout, using only Python 3."""
from decimal import Decimal as D, getcontext
from fractions import Fraction
from math import ceil, floor, sqrt

getcontext().prec = 48
lengths = 1_000_000, 1_000_000, 62_500
volume = lengths[0] * lengths[1] * lengths[2]
lower = (D(volume) / (1 << 97)) ** (D(1) / 3)
ideal = [float(lower) * t for t in (sqrt(2), sqrt(1.5), 2 / sqrt(3))]
bits = 21, 21, 22


def candidates(i):
    # A local search suffices. The lower bound is independent of this search.
    target = lengths[i] / ideal[i] / (1 << bits[i])
    return range(floor(target * .988), ceil(target * 1.012))


def pitch(i, blocks):
    # In units of 2^-33 metres, rounded up. Reserve two sites on either face.
    count = (blocks << bits[i]) - 4
    return ((lengths[i] << 33) + count - 1) // count


def search():
    for nx in candidates(0):
        a = pitch(0, nx)
        for ny in candidates(1):
            nz = (1 << 32) // (nx * ny)
            b, c = pitch(1, ny), pitch(2, nz)
            assert 2 * b >= a
            radius2 = Fraction(a*a + 4*b*b, 4*b)**2 + c*c  # in 2^-34 m units
            yield radius2, (nx, ny, nz), (a, b, c)


best, blocks, steps = min(search())
assert blocks == (4600, 5305, 176) and steps == (890435, 772102, 727273)
assert blocks[0]*blocks[1]*blocks[2] <= 1 << 32
radius = (D(best.numerator)/best.denominator).sqrt() / (1 << 34)
upper = radius + D(3).sqrt() / (1 << 35)
# Check conservative published endpoints with rational arithmetic, too.
assert Fraction(73337057, 10**12)**3 < Fraction(volume, 1 << 97)
limit = Fraction(73337384, 10**12) * (1 << 34) - Fraction(866026, 10**6)
assert limit > 0 and limit**2 > best and Fraction(866026, 10**6)**2 > Fraction(3, 4)
print("Blocks", blocks, "   pitches in 2^-33 metres", steps)
print(f"Lower bound        {lower*10**6:.12f} um")
print(f"Grid radius        {radius*10**6:.12f} um")
print(f"Including rounding {upper*10**6:.12f} um")
print(f"Gap                {(upper/lower-1)*10**6:.6f} ppm")
