# Numerical state audit

26 December 2026. The camera-dependent selection of the planar reflection now runs in
[mirrorPlane](../../engine/lakes.cpp). Its API, resource bindings and pass count are
unchanged. The remaining probes and the close-contact helper live in this directory
and in `tests/statecheck*.cpp`. Terrain credits and processing notes are in
[assets/SOURCES.md](../../assets/SOURCES.md). The Norwegian tiles adapt
[© Kartverket](https://www.kartverket.no/) DTM 10 data under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Skye and Dunes use
[regional survey data](../regions/README.md). File checksums and test outputs for the
measured build appear in [measurements.txt](measurements.txt).

The [telephoto follow-up](../lakewater/README.md#8-choosing-a-reflection-plane-at-high-magnification)
extends the live selector to the camera's actual aspect ratio and adds
`--narrow` for vertical fields of view from 0.3 to 18 degrees. Historical
measurements below predate that extension.

## Reproduce

From the repository root in Bash, using the project's C++20 and zstd prerequisites, run

```sh
research/statecheck/matrix.sh --sanitize
maps=(assets/{fjord,olden,skye,tafjord}.efh)
env FLY_JOB=cpu .cache/reserved build-statecheck/gcc/statecheck-water --holdout "${maps[@]}"
env FLY_JOB=cpu .cache/reserved build-statecheck/gcc/statecheck-water --extreme "${maps[@]}"
.cache/reserved taskset -c 14 build-statecheck/gcc/statecheck-water --bench "${maps[@]}"
```

The optional local `.cache/reserved` wrapper keeps builds and tests on the team's CPU
allocation. Omit the wrapper elsewhere and choose an available core for timing. The matrix
automatically detects the wrapper. It invokes only the named CPU targets, compares binary
traces, and stores outputs under `build-statecheck/{gcc,clang,sanitize}`. The two compilers
also run the existing lens, rotation, timeline, visibility, turn, patches and lakes tests.
The optional GCC run enables undefined-behavior and floating-point to integer overflow
checks at `-O1` with recovery disabled. The two main runs use `-O3`. Both retain
`-ffp-contract=off`. Treat the timings printed inside the correctness tests as incidental.

## Simulation and camera

[Camera and flight tests](../../tests/statecheck.cpp) cross the CPU world, packed lens and
fixed-tick boundaries. A mixed-speed reference integrates quarter-nanoseconds with integers,
separately accounting for pauses and stalls. Replay evaluates changing pilot commands,
glide, recovery and wind at the tick index. It compares 44 finite airframe values at
every tick, including control spring velocities and actuator flags. A binary
comparison across builds catches differences that an endpoint tolerance would miss.

[Fixed timesteps](https://gafferongames.com/post/fix_your_timestep/) support deterministic
integration. [Box2D's engineering notes](https://box2d.org/posts/2024/08/determinism/)
explain why the timestep alone cannot guarantee bitwise cross-platform replay. The project
already disables contraction with `-ffp-contract=off`. See the
[GCC options](https://gcc.gnu.org/onlinedocs/gcc-14.2.0/gcc/Optimize-Options.html)
and [Clang user manual](https://clang.llvm.org/docs/UsersManual.html).
This experiment shares one Linux host and math library. It does not establish equivalence
on a different CPU, operating system, or math library.

For a noncommuting analytic rotation, precess a tilted axis so the pose is
`q(t) = Rz(ωt) Rx(a) Rz(−ωt)`. The body rate is `ω (q⁻¹ z − z)`, using the
quaternion conventions in [Solà](https://arxiv.org/abs/1711.02508).
After four full cycles the exact pose is the initial one. A step-halving test distinguishes
a consistent integrator from an incorrect angular-rate frame. See also
[coning tests for attitude integration](https://arxiv.org/abs/1909.09935).

Camera tests compose the physical mounts with quaternions, apply pan, tilt, roll and
subpixel offsets, then project from an independent world-space target through the packed
lens. Near planes span 35–45 mm, axial depths extend to 1,000 km, world coordinates reach
±500 km and test widths reach 7680 pixels. Mirror tests include elevated planes and
overscan. The depth test checks strict
[reversed-Z](https://developer.nvidia.com/blog/visualizing-depth-precision/) ordering.
Six synthetic adjacent plateau tiles stress the hierarchy across seams, narrow views,
portrait and wide aspects, poles and mirror eyes beneath the plateau. An independent
long-double sphere intersection supplies points that must survive culling.

| Probe | Observed maximum or result |
|---|---|
| 184,320 camera projections | 0.00130 px reprojection error and 3.20×10⁻⁷ relative depth error |
| Rotation round trip and shortest-arc interpolation | 1.99×10⁻¹⁵ vector error and 1.78×10⁻¹⁵ rad |
| 1 Hz cone, 0.12 rad tilt, four seconds | 2.06×10⁻⁵ rad at 240 Hz, 4.00× smaller at 480 Hz |
| 50,000 mixed frames, 474,040 ticks | Exact tick count, callback order, lost wall time and remainder. Shown time within 4.55×10⁻¹³ s |
| 36 s flight, 23/59/144/240/1001 fps | 8,640 ticks per cadence, 3,041,280 bytes identical between GCC 13.3, Clang 18.1 and the instrumented build |
| 288 plateau views, 1,938 visible test points | No rejected hits. XY error ≤0.238 µm at the nearest seam and ≤3.91 mm at distant seams |

The scalar binary32 replay of `seaHit` in [grid.glsl](../../shaders/grid.glsl) compares the
rationalized small quadratic root with long double. Among 81,920 rays, 1,702 hit/sky
decisions differed, all within 6.78×10⁻⁹ radians of tangency. The sample set intentionally
concentrates 17 of each 20 rays within eight binary32 steps of the limb. This is a stress
case. Its rate does not predict frequency during play. Relative distance errors on
common hits reached 2.36×10⁻⁷
for ordinary rays and 4.90×10⁻⁴ at tangency. The angular band is narrower than a displayed
pixel by many orders of magnitude. No change is proposed. See
[PBRT on discriminant conditioning](https://pbr-book.org/4ed/Shapes/Managing_Rounding_Error)
and [Vulkan floating-point controls](https://docs.vulkan.org/refpages/latest/refpages/source/VK_KHR_shader_float_controls.html).
The scalar arithmetic isolates conditioning. It cannot certify GPU instruction selection.

## Near-ground geometry

[Terrain::elevation](../../engine/terrain.cpp) interpolates four source samples bilinearly.
[Relief](../../engine/relief.cpp) splits each 2.5 m square along the SW–NE diagonal.
The surfaces agree at vertices and can disagree between them. The distinction matters
for grazing a cliff. The
[CDLOD paper](https://www.tandfonline.com/doi/abs/10.1080/2151237X.2009.10129287)
describes the distance-dependent tessellation principle. This audit applies to the current
unmorphed highest detail near the eye.

Let A, B, C, D be SW, SE, NW and NE elevations in metres in one 10 m cell. Let
`d = A + D − B − C`. The bilinear surface includes a term `d u v`. The local
coordinates inside each of n × n finest squares are `s = fract(n u)` and
`t = fract(n v)`. Affine terms survive interpolation exactly. On the two triangles,
the interpolant of `s t` is `min(s,t)`. Therefore

```text
triangle − bilinear = d [min(s,t) − s t] / n²
maximum magnitude   = |d| / (4 n²)
mean squared error  = d² / (90 n⁴)
```

The last expression integrates both triangular halves under uniform XY area. With n = 4
the peak is |d| / 64 at each small diagonal midpoint. [meshHeight](terrain.hpp) computes
that correction from the same four input codes, with no auxiliary data.
[The independent test](../../tests/statecheck-terrain.cpp) samples actual vertices and
takes barycentric combinations. Across 655,360 random probes the maximum discrepancy
from the corrected formula was 4.56×10⁻¹¹ m. The
[aircraft contact helper](../../engine/contact.surface.hpp) agreed to 3.72×10⁻¹¹ m
after clamping the reference at sea level. This checks only surface height.

| Region | All-positive 10 m cells | Area RMS | 99.9th percentile of cell peaks | Signed extrema | Cells with peak above +25 cm |
|---|---:|---:|---:|---:|---:|
| Fjord | 11,786,847 | 13.36 mm | 0.331 m | −4.032 to +3.994 m | 11,172 |
| Olden | 11,118,962 | 11.97 mm | 0.294 m | −3.354 to +2.896 m | 8,377 |
| Skye | 5,459,114 | 1.05 mm | 0.024 m | −0.304 to +0.324 m | 4 |
| Dunes | 11,360,574 | 0.90 mm | 0.015 m | −0.058 to +0.038 m | 0 |
| Tafjord | 11,860,409 | 10.45 mm | 0.254 m | −3.018 to +2.463 m | 6,025 |

For example, at fjord XY (−3038.75, 3101.25) the CPU query is 859.924 m and the triangle
height is 863.918 m. A positive excess can leave part of the aircraft inside visible terrain.
These are vertical differences. Normal distance can be much smaller on steep slopes.
The census excludes mixed shore cells. All five tiles' outer samples match the −112 m
sentinel, so skipping the last CPU row and column has no visible height impact here.

Use the actual triangle surface for close contact queries. Keep continuous terrain models
for broader wind and survey queries where appropriate. This formula omits floating-point
shader error and camera-relative curvature. A changed vertex displacement, diagonal,
subdivision count or morph requires reevaluation against that geometry.

## Which reflection should the camera draw?

The renderer has one offscreen planar reflection. A plane at height L uses a reflected
eye at `2L − eye.z`. Two disconnected bodies at the same elevation can share it. The
[previous score](selector.hpp) treated them as competitors and faded the mirror completely
at a tie. A related failure occurred near the end of long lakes. All four viewport corners
could see the lake even when its centre was behind the camera. The selector could then
choose the ocean.

[Khronos's planar-reflection notes](https://docs.vulkan.org/tutorial/latest/Building_a_Simple_Engine/Advanced_Topics/Planar_Reflections.html)
describe the accuracy and cost of a mirrored second view. [Unity HDRP planar probes](https://github.com/Unity-Technologies/Graphics/blob/master/Packages/com.unity.render-pipelines.high-definition/Documentation~/Planar-Reflection-Probe.md)
use influence volumes and fading. This engine has no budgeted second simultaneous lake
view. The design below targets selection, with no shader or descriptor changes.

1. Estimate forward support from both the nearest point of the lake rectangle and its centre.
   The nearest point contributes most when the camera is inside the horizontal extent.
   Use actual vertical separation over range for projected inclination. The near clip
   distance regularizes a camera crossing water level.
2. Measure the ocean priority relative to the lens. With a
   [perspective projection](https://pbr-book.org/4ed/Cameras_and_Film/Projective_Camera_Models),
   a viewport's height in focal-length units is `s = 2 tan(verticalFov/2)`. The ocean
   has priority `0.033 s²`, preserving the existing scale for a unit square.
   The selector only receives the vertical field of view, so this is a square
   approximation independent of output aspect. For a lake with surface area A and
   closest distance D to its rectangle, multiply its priority by
   `(A + D² max(0,cos θ)²) / (A + D²)`, where θ is the angle from the forward axis
   to its centre. This is a soft estimate of angular support. Its influence vanishes
   over a very close lake, where the centre direction is a poor visibility test.
   [Spherical rectangle methods](https://doi.org/10.1111/cgf.12151) provide more
   exact angular measures of ideal rectangles, but real lakes are sparse and occluded.
3. Use an upper bound from area and distance to discard far bodies before square roots.
   The original fade reaches full weight when the runner-up falls to half the best
   score. Below this threshold a body cannot affect the result.
4. For every remaining pair use the [water shader](../../shaders/water.glsl)'s
   narrow-footprint interval. Heights within 0.75 m can share the reflection. Above 4 m,
   competing heights require a switch through sky. Use smoothstep between these endpoints.
   Scale the weaker score of each pair by its incompatibility and use the largest resulting
   conflict for the fade. Keep the ocean as its own plane.
5. Give each height a smooth strength between half and all of the winning score.
   Reduce its strength according to the strongest incompatible neighbour.
   The resulting weighted level is symmetric across a tie, avoiding an abrupt switch
   between two compatible heights. At a fully incompatible tie, confidence reaches zero.
   All data are local to the call. Camera cuts and replays need no filter reset.

The selector uses a fixed array for 16 height/score pairs, 256 bytes. Two of 3,456
camera poses in the six-tile test exceeded eight pairs. The maximum was nine
before final pruning, seven afterwards. Unusual larger lists rescan
the source, retaining exact contributions with no allocation. Pairwise work is quadratic
in the number of comparable bodies on the usual path. A pathological set of many
overlapping equal-size rectangles can also force quadratic source rescanning.

### Independent checks and failed alternatives

[The test](../../tests/statecheck-water.cpp) traverses the XY grid in distance order
using the [Amanatides–Woo method](https://www.eecs.yorku.ca/~amana/research/grid.pdf).
It intersects the ray with each [bilinear patch](https://pbr-book.org/4ed/Shapes/Bilinear_Patches)
by a quadratic in travelled distance. The nearer root wins, including when both
endpoints are clear and an interior minimum intersects. A quadratic approximation of the
tangent drop differs from the sphere by less than 0.08 mm up to the 20 km test distance.
The probe samples the CPU R8 water mask with bilinear weights at each first hit.
It covers vertical and diagonal rays, occluding ridges, ocean fallback, an astern lake
centre, 33 simultaneous candidates, list reversal and a distinct-height tie. This is a
geometry reference. It excludes waves, atmospheric transmission, GPU depth quantization,
aircraft occlusion, alternate displacement models and physical image radiance.

The development grid used 192 cameras in each of three categories per map. The larger
sample changes the random seed, ranges and optics. It contains 640 cameras per category
per map. Early versions used the first three regions to guide method selection.
Tafjord was evaluated after choosing the method. Low and high flights start above
sampled lake or coastal cells with 4–1800 m clearance, −89° to +6° pitch and up
to 117° absolute roll. Approaches start 400–3100 m
away, pointing roughly toward a lake. Vertical fields of view span 30°–104°. A 13 × 9
grid of rays probes each 16∶9 viewport. Rays within 0.75 m of the selected level receive
the plane's confidence, and other water hits receive zero. This strict measure excludes
partial reflection support outside the full-weight interval. For each pose, the largest
number of water hits whose levels fit inside any 1.5 m interval gives a one-plane upper
bound. It assumes unit confidence and perfect knowledge of all sampled depths.

| Camera category | Water hits | Previous agreement | Live agreement |
|---|---:|---:|---:|
| Fjord lake | 47,162 | 90.73% | 97.70% |
| Fjord coast | 51,486 | 93.08% | 97.71% |
| Fjord approach | 17,924 | 89.38% | 92.62% |
| Olden lake | 42,052 | 86.89% | 91.86% |
| Olden coast | 51,805 | 95.83% | 99.28% |
| Olden approach | 10,138 | 70.58% | 72.78% |
| Skye lake | 39,751 | 81.81% | 90.51% |
| Skye coast | 59,860 | 98.66% | 99.53% |
| Skye approach | 12,819 | 50.54% | 63.99% |
| Tafjord lake | 42,597 | 95.44% | 97.08% |
| Tafjord coast | 51,585 | 100.00% | 100.00% |
| Tafjord approach | 10,152 | 73.33% | 74.12% |
| Combined | 437,331 | 90.96% | 94.81% |

Of 7,680 poses, 3,623 had water on over half the rays. The number of these views with
less than half of the water supported fell from 191 to 61. The theoretical one-plane
bound was 428,946 hits or 98.08%. On Tafjord alone the weighted score improved from
95.54% to 96.29% and the majority-view misses fell from eight to two.

The motion probe moves at 156 m/s and turns the camera at −0.62 rad/s for 240 samples
at 120 Hz. It breaks continuity whenever the eye is within two metres of terrain.
Among 204,925 successive valid pairs, changes greater than 0.25 in confidence fell from
82 to zero. A level change over 0.75 m counts against the larger endpoint confidence.
The largest remaining confidence change was 0.0497, with a 0.2533 m maximum level step
when both weights exceeded 0.5. These metrics describe selector changes only. The motion
probe counts transitions even when water has left the frame.

A [4 × 4 screen quadrature](projected.hpp) sampling actual ground heights achieved
94.70% static agreement and 82 misses. It produced 1,685 jumps over 0.25 in motion,
as sparse sample rays crossed shoreline boundaries. A [two-pass estimator](compatible.hpp)
obtained 94.01% agreement and 72 misses and used the winning plane as an asymmetric
anchor. Its worst high-confidence level step was 0.627 m.

The separate `--extreme` sweep changes the seed, clearance to 2.5–4,000 m, roll to
±180°, pitch to −90° through +18°, vertical field of view to 18°–123° and approach
distance to 150–4,500 m. Each aspect uses the same 2,688 cameras, with 314,496
sample rays per aspect. GCC and Clang produced identical reports on this machine.

| Aspect | Prior agreement | Live agreement | Prior / live majority misses |
|---|---:|---:|---:|
| 9∶16 | 91.10% | 94.10% | 50 / 26 |
| 16∶9 | 90.66% | 93.99% | 40 / 18 |
| 3.2∶1 | 90.25% | 93.79% | 40 / 15 |

Across 205,323 extreme moving pairs the prior selector had 71 jumps above 0.25.
The new peak was 0.246. Its worst high-confidence level step was 0.4182 m.
The selector sees the same choices at every aspect when vertical field of view and
pose are held fixed. This sweep measures how much water those choices support.

### CPU cost

[The benchmark](bench.hpp) alternates each method's order, discards one warm-up pass,
includes individual steady-clock timing overhead and accumulates return values.
These are elapsed nanoseconds per call on logical CPU 14 of a Ryzen 7 7840HS, with
GCC 13.3 at `-O3 -ffp-contract=off`. Other cores were busy. Within each timing window
the camera and lake metadata were already resident. The final row duplicates the first
three tiles at a northern translation, exercising 562 bodies and 31,472 bytes of lake
metadata. It models atlas scale independently of the mix of regions in the live world.

| Input | Calls per method | Prior p50 / p95 / p99 | Live p50 / p95 / p99 |
|---|---:|---:|---:|
| Fjord | 4,608 | 330 / 691 / 811 | 381 / 822 / 1,082 |
| Olden | 4,608 | 511 / 852 / 1,042 | 481 / 1,062 / 1,583 |
| Skye | 4,608 | 200 / 321 / 401 | 200 / 411 / 561 |
| Tafjord | 4,608 | 831 / 1,152 / 1,332 | 861 / 1,433 / 1,763 |
| Six tiles | 17,280 | 1,533 / 2,385 / 2,645 | 1,062 / 1,733 / 2,134 |

All individual tiles had higher p99. The early rejection of distant lakes is most useful
in the larger atlas. Six-tile p99.9 was 18,144 ns before and 12,744 ns after. These tails
include scheduling noise. The selector adds no persistent storage, GPU transfer or
draw call. It can change the reflected view and therefore which objects are culled.
These CPU timings do not establish an end-to-end rendering speedup.

### Remaining limitations

Distant approaches in Skye remain the least reliable. Of 640 approach poses, 484 saw
both sea and lake and only six had water on over half the viewport. The one-plane
ceiling was 83.41%. The live method missed one of those six majority views, while the
prior method missed none. Rectangular lake extents are a poor proxy for actual projected
wet area behind narrow ridges. Flood order also matters.
Reversing the source raster and transforming the labels back changed 0.51% of the union
of marked lake cells on Fjord and Olden, 0.94% on Skye and 0.35% on Tafjord.
The selector handles nearby quantized levels but leaves flood topology unchanged.
Independent field classification and terrain occlusion are distinct from this ranking task.
