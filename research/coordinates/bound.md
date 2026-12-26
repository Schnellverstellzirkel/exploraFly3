# How close can 12 bytes get?

**Question.** Suppose a fixed 96-bit address must identify any real point in
a 1,000 × 1,000 × 62.5 km box. What is the smallest possible worst-case 3D
position error if two points at the same height must decode to the same height?

This last condition means reconstructed Z is a function of input Z alone.
It allows an arbitrary choice of X and Y codes at each level. It does not
require exact height. The box is Cartesian. Each address is independently
decodable with fixed constants, with no side information about the point.

| Result | Worst-case Euclidean point error |
|---|---:|
| Lower bound for every such code | ≥ 73.337057 µm |
| Upper bound for the code below, including initial rounding | ≤ 73.337384 µm |

The gap between the unrounded bounds is 4.443 parts per million. This is a
conditional geometric result. It says nothing about speed, repeated updates
or the best representation when equal heights may separate.

## Lower bound

Let the horizontal rectangle have area A, the box have height H, and V = AH.
Suppose a decoder uses at most N codes and has worst-case error r.

1. Group codes by their reconstructed height. For height i, let nᵢ be the
   number of codes and hᵢ the span between the lowest and highest input
   heights mapped there. Use suprema and infima if the endpoints are open.
   The spans cover the input height range, so their lengths sum to at least H.
2. At one extreme of that span, vertical error approaches at least hᵢ/2.
   Every horizontal point at that input height must use one of the same nᵢ
   codes. Hence nᵢ disks with squared radius at most r² − hᵢ²/4 must cover
   the rectangle, allowing a limit at an open endpoint.
3. Repeat this rectangle and its disks by translation to cover the plane.
   Kershner's disk covering theorem requires density at least 2π/√27.
   Thus A ≤ (3√3/2) nᵢ (r² − hᵢ²/4).
   [Fejes Tóth, 1995, p. 445](https://link.springer.com/content/pdf/10.1007/BF02574055.pdf#page=1)
   states the theorem and its sharpness.
4. Multiply by hᵢ. The maximum of h(r² − h²/4) for 0 ≤ h ≤ 2r occurs at
   h = 2r/√3. Substitution gives A hᵢ ≤ 2 nᵢ r³.
5. Summing yields **V ≤ 2 N r³**, hence **r ≥ ∛(V / (2 N))**. Insert
   V = 6.25 × 10¹⁶ m³ and N = 2⁹⁶. With 95 bits, the lower bound rises to
   92.398902 µm.

The argument also works if a reconstructed height serves several disjoint
input intervals. Their combined span can only increase the extremal error.
The continuous box assumption is important. A finite list of known points
or an available group origin changes the information provided to a decoder.

## A construction

Place points on horizontal rows, shifting every odd row by half the X pitch.
Repeat the *same* pattern on each height layer. At the theoretical limit the
horizontal triangles would be equilateral, with X pitch √2 r, row spacing
√(3/2) r and layer spacing 2r/√3. The dimensions below approximate those
proportions while allowing compact integer addresses.

| Axis | Blocks | Index bits inside each block | Pitch in units of 2⁻³³ m | Pitch |
|---|---:|---:|---:|---:|
| X | 4,600 | 21 | 890,435 | 103.660277 µm |
| Y | 5,305 | 21 | 772,102 | 89.884503 µm |
| Z | 176 | 22 | 727,273 | 84.665720 µm |

The product of the three block counts is 4,294,928,000, which fits in 32 bits.
Inside a block, 21 + 21 + 22 = 64 bits suffice. This is arithmetic on indices.
It allocates no array of blocks. A collection in one block can store its
32-bit number once, provided the association with that block is known.

For pitches a, b and c in metres, the point at integer indices i, j, k is

```text
X = (i + (j mod 2)/2) a
Y = j b
Z = k c
```

In [layers.hpp](layers.hpp) coordinates are first rounded to a multiple of
u = 2⁻³⁴ m. The code finds the nearest candidate in each row parity and
selects the smaller squared horizontal error. Both candidates use the same
height. Integer intermediates avoid ambiguous floating-point comparisons.
The edge of the box is a multiple of u on each axis. Reserving extra sites
allows the same search there. Projecting each candidate onto the closed box
can only decrease its distance from the input.

The horizontal triangles have base a and height b. Their circumradius is
(a² + 4b²)/(8b). The nearest layer is at most c/2 away. By the triangle
inequality, an upper bound including the initial rounding is

```text
sqrt( ((a² + 4b²)/(8b))² + (c/2)² ) + sqrt(3) u/2
```

[derive.py](derive.py) searches nearby integer block counts, recomputes the
result with decimal arithmetic and checks the conservative bounds with
fractions. The ideal mapping is defined on a continuous box. The C++ test
measures errors against the binary64 inputs it receives. Any prior
measurement, coordinate conversion or input error is additional.

## Fair comparisons

At equal point density, write d = ∛(V/N). An ideal grid with independent
coordinates and equal spacing has worst-case error √3 d/2 ≈ 80.020 µm.
Equal spacing minimises the sum of squared pitches for a given product.
The construction here improves that radius by **8.35%** while preserving
equal heights. The power-of-two baseline in the experiment leaves extra
space around the box and has a larger 91.553 µm radius.

Relax the height rule and a body-centred cubic grid can do better. At the
same nominal density, its ideal radius is √5 ∛2 d/4 ≈ 65.078 µm. Those
ideal-density comparisons omit finite edge and packing costs.

For the tested power-of-two layouts let s = 2⁻¹³ m. X and Y have pitch s,
Z has pitch s/2. With straight rows, the radius is 3s/4. Shifting every
odd Y row by s/2 in X gives √29 s/8. Shifting X and Y together on odd Z
layers gives BCC. Its cells are truncated octahedra with vertices given by
signed permutations of (s/2, s/4, 0), so the radius is √5 s/4. Points
(0, 0, s/4) and (s/2, s/2, s/4) choose different Z layers in that grid.

The geometry has precedents. [Liu et al., 2026, tables 2–3](https://arxiv.org/pdf/2608.00495#page=7)
compare prisms and truncated octahedra, and their
[December preprint, section III.B](https://arxiv.org/pdf/2612.12789#page=4)
uses parity to store BCC indices. This note derives a bound for the
equal-height condition and tests a concrete address layout. It makes no
claim of publication priority or a speed record.

## A shortcut with a strict range

[nearby.hpp](nearby.hpp) permutes the same 96 bits. Bias the three indices
to nonnegative integers I, J, K. Keep the low 24 bits of I and 26 bits of K.
The remaining 46 bits store one integer M.

```text
Ycount = 5305 × 2²¹
M = J + Ycount × (floor(I / 2²⁴) + 575 × floor(K / 2²⁶))
```

There are 575 possible high X values and 11 high Z values. Their product
times Ycount fits in 46 bits. Division and remainder recover every index.

For a point known to be nearby, the low parts of X and Z pick a unique
representative in the window of one period centred on the reference.
If a low part is below the window's cut it belongs to the next period.
Subtract Ycount for that X carry and 575 × Ycount for that Z carry.
The unknown base periods cancel when subtracting the reference. The low
32 bits then recover the signed row difference, and the low bit of M
supplies the half-row shift. All wrapping arithmetic is unsigned.

The benchmark uses a conservative domain. Both points must be at least
1 m inside the box and absolute differences must be below 869 m in X,
193,025 m in Y and 2,840 m in Z. These margins keep index differences below
half a period on each axis. **Proximity must be established independently.**
A far point can alias a nearby one. Use the general decoder when uncertain.
The integer differences are exact in this domain. Returning a float can
add further error, including rounding of the reference remainder.
