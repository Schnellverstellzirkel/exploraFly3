# Step 1.2 · From fixed sites to a moving camera

## Which operations actually depend on the eye?

The engine already supplies world points, displacements and a right-handed basis.
For eye E, point P and displacement v, write B for the matrix whose columns are
the camera's right, forward and up axes in world coordinates. Then

```
relative world offset = P − E
camera point          = transpose(B) (P − E)
camera displacement   = transpose(B) v
```

Depth is the second component. Use the first form for
[view.glsl](../../shaders/view.glsl), which already applies the rotation.
[frame.hpp](frame.hpp) implements the alternatives with one camera per scan.
The dot products fix the evaluation order as multiply, FMA, FMA.
[scan.hpp](scan.hpp) fuses unpacking, displacement, optional rotation and
optional narrowing. There is no temporary displacement array. Full precision
remains appropriate for live simulation and nearby cockpit parts.

[Render relative to eye](https://virtualglobebook.com/Under_the_Hood_of_Virtual_Globes.pdf#page=36),
[Epic's translated-world workflow](https://dev.epicgames.com/documentation/unreal-engine/large-world-coordinates-rendering-in-unreal-engine-5?lang=en-US)
and [PBRT's camera frame](https://pharr.org/matt/blog/2018/03/02/rendering-in-camera-space)
motivate separating translation from rotation.
[Schütz et al.](https://arxiv.org/abs/2204.01287) partition fixed points into
independent batches and vary the fetched precision.
[AMD's meshlet paper](https://gpuopen.com/download/Towards_Practical_Meshlet_Compression_paper.pdf#page=4)
uses a common quantization grid to avoid seams. Here fixed points keep the
[existing 96-bit positions](../coordinates/bound.md) at every distance.

### One shared pivot

For a group in one block, keep the 64-bit payload per point plus a block ID
and exclusive end index per group. At 256 sites this costs 8.03125 bytes per
site. Independent 12-byte addresses also have a general reader. Groups restart
the packets of 16 at their own boundaries. Each final packet is unpadded.

For one axis let s be the pitch, in X half-steps or whole Y and Z steps.
Let q be the nearest integer to E/s and r = q s − E. If floating division
rounds onto a half-integer, check the sign and size of the residual to
correct q. The pivot need not itself be a valid joint lattice point.
For the integer site index I, evaluate

```
d = fma(I − q, s, r)
```

All inputs to this FMA are exact binary64. The integer difference is below
2³⁵. The snapped eye fits in 53 bits of 2⁻³⁴ m ticks. If q is nonzero,
the eye and snapped eye have the same sign and differ by at most a factor
of two, so [Sterbenz's lemma](https://www.tuhh.de/ti3/paper/rump/OzOgRuOi09.pdf#page=8)
applies. For q = 0 subtraction is exact as well. FMA rounds once even if
the product alone would lose low bits. This gives the same offset as
subtracting the eye from the original decoded site. At the outermost blocks
the exact path clamps between the rounded offsets to the two faces, using
monotonicity. An inexact block-origin subtraction never forces a fallback.

### When can one binary32 FMA give the exact same output?

The pitches are exactly representable. Restrict a group to |I − q| ≤ 2²⁴
on each axis. The result magnitude is below 2¹¹ m. If r is itself a
binary32 value on the 2⁻⁴² m grid, the exact sum fits binary64. One float
FMA therefore agrees bit for bit with the double FMA narrowed to float.

A second sufficient test works for other phases. Set t = 2⁻³⁴ m.
For |I − q| ≥ 20, magnitude exceeds 2⁻¹⁰ m even at the smallest pitch.
All relevant binary32 rounding midpoints then lie on the t grid.
The integer product is always on this grid. If r and float(r) are in the
same open tick interval, the two real sums cannot straddle a midpoint.
Require the distance from r to either endpoint to exceed 2⁻⁴³ m, the
largest half-ULP of the intermediate binary64 sum. That intermediate rounding
cannot reach a midpoint either. Test each remaining integer −19…19 directly.
Test once per eye axis, then check group ranges. A failed test uses binary64.

This certified 69,657 of 100,000 random eyes in a ±64 × ±64 × ±4 km sample,
before testing group range. [verify.cpp](verify.cpp) swept all 201,326,598
single-axis differences for two eligible eyes, including one at 59 m altitude.
It separately checked 6,043,243 point/eye pairs, all values of the three
payload fields, signed zero, poles, faces, ties, short packets and both store
types. GCC 13.3 and Clang 18.1 matched the scalar reference for exact paths.

### How accurate is the display-only version?

[Folded](frame.hpp) absorbs each pitch into the corresponding camera matrix
column and rotates the small residual once. Three float FMAs per output
component then include both translation and rotation. Block differences and
payloads are summed as floats. The sum is integer-exact in the nearby domain.
Farther out, if rounding the block difference matters, its magnitude exceeds
2²⁴ while the local index is smaller than 2²². The block term can therefore
be at most 4/3 times the whole index difference. This limits cancellation.

A conservative estimate for an orthonormal basis and normal arithmetic uses
u = 2⁻²⁴. The two index roundings contribute less than 2.34u relative error
per nonzero index difference. Each scaled coefficient contributes about u.
The three FMAs along any term's path contribute at most
[γ₃ = 3u/(1−3u)](https://www.tuhh.de/ti3/paper/rump/Ru11alt.pdf).
Allow 7u combined for the scaled-index summands and 5u for the residual
summand, including double preparation. Since |r| ≤ |d| componentwise,
|s(I−q)| ≤ 2|d|. The elementwise absolute rotation has spectral norm at most
its Frobenius norm √3. Thus 19√3 u times the displacement norm bounds the
combined 3D error under those assumptions. There is no componentwise
relative guarantee for a nearly cancelling dot product.

Across the tested sites the largest observed displacement-relative 3D
error was 2.074 × 10⁻⁷. For the 1,169,297 in-frame sites at 3,840 × 2,160,
56° vertical field of view, the maximum displacement on screen was
0.000528 px with the folded transform and 0.000230 px with binary64 then
float. These CPU projections use double division after the transform.
The [73.34 µm storage bound](../coordinates/bound.md) is separate.

### Throughput

Median CPU ns/site on logical CPU 14 of a Ryzen 7 7840HS. Nearby groups of
256, arbitrary eye (−4400.123456789, 9230.11111111, 59.056789) m. Ordered
by GCC / Clang. Each row uses the same decoded site positions.

| To three floats | 4,096 cached writes | 2,097,152 streaming writes |
|---|---:|---:|
| Offsets from doubles | 0.309 / 0.296 | 0.916 / 0.875 |
| Exact offsets from shared groups | 0.214 / 0.177 | 0.452 / 0.435 |
| Camera from doubles | 0.327 / 0.499 | 0.850 / 0.972 |
| Decode 96 bits to double offsets, then rotate | 1.013 / 1.103 | 2.259 / 2.472 |
| One-pass 96-bit camera | 0.937 / 0.937 | 0.999 / 1.052 |
| Exact shared camera | 0.689 / 0.836 | 0.755 / 0.894 |
| Display-only shared camera | 0.224 / 0.222 | 0.423 / 0.389 |

[Results](transforms.csv) include distant and scattered inputs, doubles as
output, hardware counters, paired speedups and wall time. Each case used
21 shuffled passes with a warmup after switching. The two-pass label for
offsets means the previous 96-bit reader alone. Streaming runs include
a fence. Compact grouping saves input traffic, but requires spatial locality.
For scattered camera reads the full-double baseline was usually faster.
Encoding, reordering, allocation, visibility and subsequent rendering are
excluded. These rates are specific to this machine under concurrent load.

## What belongs in the production renderer?

For [128 m pages](../../engine/visibility.hpp) with two 16-bit horizontal
coordinates, the pitch is exactly 1/512 m. Store bin centres. Subtract the
eye's bin as integers, then add a shared sub-bin residual. [pages.glsl](../../shaders/pages.glsl)
uses one 16-byte PageEye per camera. TwoSum retains the low part of eye minus
atlas origin on the CPU. Absolute bin indices fit signed 32 bits throughout
the test box and differences within 32,768 m convert to float exactly.
This keeps the precision gain in the shader while leaving static plant
arrays in device memory. Quantization still costs up to 0.977 mm per axis.

### Check the shader itself

[GPU check](gpucheck.cpp) dispatches the same [view](../../shaders/view.glsl)
and page functions with 12 poses, including camera roll, poles and subpixel
offsets. All 786,432 offset pairs per GPU agreed with the CPU calculation.
The worst screen arithmetic error across the RTX 4060 Laptop and Radeon 780M
was 0.000602 px using the pivot, 0.0351 px subtracting within a page, and
483.181 px subtracting world floats. Tiny depth amplifies the last case.

At 10–100 m the RMS screen displacement from the stored coordinates alone
was 0.0704 px. It rose to 0.707 px at 1–10 m and 6.54 px at 0.11–1 m.
The XY storage grid is suitable for roots seen from flight distances.
Cockpit detail needs local geometry. The storage comparison includes
narrowing Z to float. [Raw GPU results](gpu.txt) use log-depth bands numbered
0 through 4 with the final band ending at 8,250 m. Resolution is 3,840 × 2,160.

One device-local compute pass read 16 MiB and wrote 16 MiB of projected
vectors for 1,048,576 positions. RTX median times were 43.97 µs (world),
45.92 µs (page) and 46.08 µs (pivot). Radeon medians were 505.88, 508.37
and 508.57 µs. Distributions overlap. These are isolated dispatch timestamps,
65 shuffled passes after 15 warmup rounds. Repeated buffers may be cached.
They exclude uploading, validating, vertex processing and rasterization.
Both devices passed Khronos validation for the accuracy run.

### Which page bounds need to be read?

[Assarsson and Möller](https://www.cse.chalmers.se/~uffe/vfc.pdf) derive
support-vertex tests. [Giesen](https://fgiesen.wordpress.com/2013/02/02/frustum-culling-turning-the-crank/)
examines SIMD and cache layout. Start with the packed Lens and five inward
half-spaces including the actual jitter and reversed-depth near plane.
A plane is n·p + d ≥ 0. For two planes with opposite Z signs, multiply
each by the absolute Z coefficient of the other and add. Z cancels, and
every visible point must still satisfy the new inequality. This is
[Fourier–Motzkin elimination](https://courses.grainger.illinois.edu/cs473/fa2019/lectures/lecture20.pdf).
Pairing against a global height envelope gives up to five additional cuts.
A tighter envelope particularly helps steep dives.

Expand each cut by h(|nx|+|ny|), where h = 64 m plus the supplied horizontal
overhang and motion allowance. Intersect these inequalities on each row
with the exact disc-vs-square range interval. This produces a single run of
candidate columns *before reading any page*. The surviving planes become
linear upper bounds on minZ or −maxZ. SSE2 checks four consecutive pairs of
heights together and emits set bits of 64-page masks in row-major order.
The fallback works on other architectures and grids narrower than four.

Curvature can lower any point by at most the chart drop at distance
range + 2√2 h. Apply that bound to the bottom only. Both planar and curved
geometry are enclosed. The arithmetic cushion is 64 binary32 unit roundoffs
times the sum of reach, drop, atlas height magnitude and eye height,
scaled by 1 + |tangent| on side planes. It covers the few rounded operations
of the intended shader and CPU checks with margin. It is an engineering
allowance. Arbitrary shader displacements and unbounded heights are outside
the model. The caller must enclose all deformed geometry. The rejection is
conservative and can leave false positives. No depth occlusion is assumed.

[tests/visibility.cpp](../../tests/visibility.cpp) checks 1,095,168 pages
over 1,536 camera configurations. The GCC run emitted 140,776 pages.
For 50 rejected boxes that passed independent corner supports, long-double
clipping of all six faces confirmed no intersection. Clang's deterministic
random sequence differs because argument evaluation order may differ.

| CPU µs per view at 3.5 km | Square | 8×8 hierarchy | Projected rows scalar | Engine | Engine p90 |
|---|---:|---:|---:|---:|---:|
| Dense | 17.45 | 7.98 | 4.58 | 2.37 | 2.62 |
| Olden | 12.33 | 4.32 | 3.48 | 2.40 | 2.46 |
| Fjord | 13.40 | 5.73 | 3.58 | 2.23 | 2.36 |
| Dive | 13.29 | 3.15 | 1.45 | 0.97 | 1.08 |

[Page timings](pages.csv) include writing the visible ID list. The hierarchy
may emit in tile order. The other paths emit in ascending order. One sample
averages two sweeps of 160 moving poses. Percentiles summarize 11 shuffled
samples. Wall times show scheduler interference. [Workload](pages.cpp)
uses a synthetic dense field and bounds derived from terrain adapted from
[© Kartverket, CC BY 4.0](../../assets/SOURCES.md). Survey tiles repeat to
fill a 960 × 640 atlas with 4.69 MiB of page metadata. Water and high plateaus
are skipped by deterministic elevation rules. These are models of occupancy,
not timing of actual forest draws. The hierarchy costs another 75 KiB.
The engine uses no extra index or per-frame allocation.

## Reproduce from the project root

Use an available pinned CPU. During the shared work session prefix each
build and run with `.cache/reserved`. The timing helpers require Linux.
The transform benchmark uses AVX-512 F, DQ, VL and VBMI2. The production
page code needs none of those extensions.

```sh
out=build-space
mkdir -p "$out"
flags='-std=c++20 -O3 -ffp-contract=off'
for cc in g++ clang++; do
    "$cc" $flags -march=native research/space/verify.cpp -o "$out/verify"
    taskset -c 14 "$out/verify"
    "$cc" $flags -march=native research/space/bench.cpp -o "$out/bench"
    taskset -c 14 "$out/bench" 4096 21
    taskset -c 14 "$out/bench" 2097152 21
done
g++ $flags research/space/pages.cpp engine/heights.cpp -lzstd -o "$out/pages"
taskset -c 14 "$out/pages" 11
make -s BUILD="$out" -j2 "$out/visibility.ok" "$out/space-gpu"
for gpu in 4060 780M; do
    FLY_GPU=$gpu tools/validate "$out/space-gpu"
    FLY_GPU=$gpu "$out/space-gpu" --bench
done
```
