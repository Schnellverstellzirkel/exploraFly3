# How should an empty world represent a point?

Research note · 26 December 2026

**Start with a frame and a subtraction.** A frame defines an origin, three
axes and a unit. One triple describes a location in that frame. Two locations
give a displacement. We can do all of this without deciding what occupies
the space. [PBRT, coordinate systems](https://www.pbr-book.org/4ed/Geometry_and_Transformations/Coordinate_Systems)
and [points](https://pbr-book.org/4ed/Geometry_and_Transformations/Points)
give the mathematical background.

My baseline is three binary64 coordinates per independent point, in metres.
Keep the frame implicit when many points share it. Subtract in the common
frame. Narrow the result only when its required precision permits it.

```text
A = (100000.000, 0, 0) m
B = (100000.001, 0, 0) m

float32(B) − float32(A)     → 0 mm
float32(B − A)              → 1.0000000475 mm    when A and B start in binary64
```

Changing the origin leaves displacements unchanged in exact arithmetic.
If the axes differ too, rotate the displacement into the desired frame.
The eventual shape of the world is a separate choice. On a globe, local up
varies by location. A fixed Z coordinate in this experiment would not measure
altitude everywhere on Earth. [PROJ documents the distinction](https://proj.org/en/stable/operations/conversions/topocentric.html).

## What established systems do

| Evidence | Relevant idea | Where it helps |
|---|---|---|
| [Jolt Physics, Big Worlds](https://github.com/jrouwe/JoltPhysics/blob/master/Docs/Architecture.md#big-worlds-big-worlds) | Optional double positions, single-precision results relative to a nearby base | Independently stored positions and local queries |
| [Unreal Engine 5 large worlds](https://dev.epicgames.com/documentation/en-us/unreal-engine/large-world-coordinates-in-unreal-engine-5) and [translated world space](https://dev.epicgames.com/documentation/en-us/unreal-engine/large-world-coordinates-rendering-in-unreal-engine-5) | Double variants on the CPU, high/low float pairs where needed, early conversion to a nearby frame | Carrying large coordinates through lower-precision arithmetic |
| [X-Plane scenery format](https://developer.x-plane.com/article/dsf-file-format-specification/) | Scaled integer storage, double-precision conversion to local Cartesian coordinates | Compact fixed data in an actual flight simulator |
| [big_space](https://docs.rs/big_space/latest/big_space/) and [Kühnert's 2025 thesis, §2.4](https://d-nb.info/1383361673/34) | An integer cell and a local position, or a translated origin | A large range with small local coordinates |
| [Axelsson et al., EuroVis 2017](https://alexanderbock.github.io/papers/eurovis17-axelsson-dynamic_scene_graph.pdf) | Dynamically selected reference frames | Extreme separations between relevant spatial scales |

These are compatible techniques. A moving origin changes which coordinates
are used for a calculation. It need not change a single stored world point.
Repeatedly translating rounded coordinates can accumulate error.

## What the numbers say

IEEE binary32 and binary64 have 24 and 53 significant binary digits for
normal numbers. Between powers of two, spacing is
`2^(floor(log2(abs(x))) − (digits − 1))`. It applies per coordinate, so
large X does not consume any precision in Z. [IEEE formats](https://docs.oracle.com/cd/E19059-01/stud.9/817-6702/ncg_math.html).

[The test](check.cpp) shifts a pair separated by 1 mm along X through 62,500
equally spaced phases of one binary32 interval. It avoids exact half-way ties.

| X near | Spacing of adjacent binary32 values | Pairs that collapsed | Largest gap error after subtracting first |
|---:|---:|---:|---:|
| 1 km | 0.061035 mm | 0% | 0.0475 nm |
| 10 km | 0.976563 mm | 0% | 0.0475 nm |
| 100 km | 7.8125 mm | 87.2% | 0.0475 nm |
| 499.999 km | 31.25 mm | 96.8% | 0.0689 nm |

Near 100 km the input gap spans 12.8% of one interval. Only that fraction of
uniformly shifted pairs straddles a rounding boundary. Those pairs return
7.8125 mm. The others coincide. This is a geometric prediction, independent
of CPU speed. Zero collapses at smaller distances still permit gap error.

## Could a 12-byte point do better?

For comparison, I chose a **test box** of 1,000 × 1,000 × 62.5 km centred
on the origin. I added one optional constraint for a separate experiment.
Points sharing a Z value must reconstruct at the same Z, regardless of X and Y.
Neither assumption is a game requirement.

Recent work by Liu et al. uses the body-centred cubic grid (BCC) to reduce
error in compressed scientific data. Its two alternating layers share a
parity bit. The [August 2026 paper](https://arxiv.org/abs/2608.00495)
compares cell shapes. The [8 December 2026 preprint, §III.B](https://arxiv.org/pdf/2612.12789)
describes the bit representation and GPU grouping. These papers evaluate
compression. Their throughput numbers do not predict the cost of a game query.

I tested the grid geometry and adapted the storage for individually addressable
points. The alternative uses staggered horizontal rows and independently
rounded height. [The derivation](bound.md) gives its worst-case error, the
best possible lower bound used here and the conditions on the faster decoder.

| Stored representation | Bytes per point | RMS error | Largest sampled error | Same Z stays level |
|---|---:|---:|---:|:---:|
| Three binary64 values, the input reference | 24 | 0 | 0 | Yes |
| Three world binary32 values | 12 | 9,475.66 µm | 22,052.77 µm | Yes |
| Local binary32 in a known 256 m cell | 12 + cell address | 2.88 µm | 6.51 µm | Yes¹ |
| Power-of-two fixed steps | 12 | 52.86 µm | 91.10 µm | Yes |
| Offset rows, same steps | 12 | 52.11 µm | 81.68 µm | Yes |
| BCC, same steps | 12 | 47.02 µm | 68.11 µm | No |
| Staggered layers fitted to the box | 12 | 45.75 µm | 73.09 µm | Yes |

One million uniform binary64 inputs. Errors are 3D distances to those inputs.
RMS is the square root of the mean squared distance. The cell test uses the
closest multiple of 256 m on each axis as its origin. ¹Its Z origin depends
only on Z. Address costs vary with sharing. The fitted grid uses more of the
available codes than the power-of-two grids. The comparison of cell shapes
at equal density is in [the bound](bound.md#fair-comparisons).

**What failed.** A pair straddling a 256 m cell boundary returned 1.00708 mm
with local floats. In the BCC example, equal input heights came back 61.04 µm
apart. In all four integer grids, ten thousand 10 µm increments starting at
a grid site and rounding after each addition produced zero displacement
instead of 10 cm. A changing point needs more precision or a retained remainder.
[Van den Bergen discussed this issue at GDC 2019](https://media.gdcvault.com/gdc2019/presentations/van-den-bergen-gino-math-for-game-devs.pdf#page=11).

## What the CPU paid

The measurements below describe the first reader. [The follow-up](scan.md)
uses the same 96-bit addresses in groups of 16, computes two quotients in
parallel and checks when a block origin can be reused exactly. On the same
machine it beat doubles on large scans. Small scattered arrays still favoured
doubles. The follow-up also measures full double output and isolates the
effect of the smaller input with a padding control.

[The microbenchmark](bench.cpp) reads contiguous point triples and writes
three binary32 offsets per point from one common reference. Entries are
nanoseconds of **thread CPU time per point** on one logical CPU of the
Ryzen 7 7840HS. Lower is faster. Each entry is the median of three run
medians. Each run shuffled the methods for 31 passes.

| Method | GCC, 4,096 | Clang, 4,096 | GCC, 2,097,152 | Clang, 2,097,152 |
|---|---:|---:|---:|---:|
| World binary64 | 0.293 | 0.494 | 1.408 | 1.503 |
| Local binary32 + shared origin | 0.928 | 0.472 | 1.106 | 1.077 |
| Fitted layers, general decode | 3.915 | 3.077 | 4.150 | 3.850 |
| Same sites, nearby shortcut | 0.474 | 1.888 | 0.999 | 1.964 |
| Shared block, full reconstruction | 0.708 | 2.105 | 0.853 | 2.159 |
| Shared block, float multiply-add | 0.665 | 1.174 | 0.933 | 1.292 |

I repeated the series after high background CPU load subsided. The table
uses the second series. [Both series](measurements.txt) include wall time,
tails and output errors. Thread time excludes time waiting to run but is
still sensitive to shared caches, clock changes and bandwidth contention.
These are exploratory measurements. Compiler, working set and layout
changed the order. The compact form has no general speed win here.

Groups contain 256 points in a 128 m cube about a common centre. Shared
origins cost 24 bytes per group for the local floats. Shared layer addresses
cost 4 bytes per group plus 8 per point. The timed operation excludes
encoding, finding neighbours, grouping and rendering. The final conversion
to float adds error, so the 73.34 µm storage bound does not apply to that
output. The largest observed output error for the layered format was 93.63 µm.

### Does XYZ have to be one triple?

[A separate layout test](layout.cpp) holds all points in a single 128 m cube.
It changes the input and output layouts together. Each pair of tests checks
that the two layouts give identical offsets. With 2,097,152 points, the
median thread CPU times in ns per point were

| Input | GCC triples | GCC separate arrays | Clang triples | Clang separate arrays |
|---|---:|---:|---:|---:|
| World binary64 | 1.368 | 1.338 | 1.495 | 1.412 |
| Local binary32 | 0.889 | 0.989 | 0.891 | 0.947 |
| Compact nearby address | 0.937 | 0.999 | 2.789 | 0.971 |

Clang generated scalar arithmetic for the compact triples and packed vector
arithmetic for the three separate word arrays. GCC vectorised both. The
separate arrays helped Clang on this calculation. Ordinary local floats
were faster as triples in this large single-cell test. CPU load was variable
and neither layout includes the cost of transposing existing data.

## Reproduce on Linux

From this directory, with Python 3 and a C++20 compiler, run

```sh
python3 derive.py
out=$(mktemp -d)
for compiler in g++ clang++; do
  for program in check bench layout; do
    "$compiler" -std=c++20 -O3 -march=native -ffp-contract=off \
      "$program.cpp" -o "$out/$compiler-$program"
  done
  "$out/$compiler-check"
done
for run in 1 2 3; do
  for compiler in g++ clang++; do
    taskset -c 4 "$out/$compiler-bench"
    taskset -c 4 "$out/$compiler-layout"
  done
done
```

Use an available logical CPU in place of 4. Either compiler can be omitted.
The checks cover negative coordinates, invalid inputs, box faces, block
boundaries, rounding ties, translated pairs and the local shortcut.
No engine package, window, GPU or asset is involved.
