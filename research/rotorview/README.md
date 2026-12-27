# Finite shutter on the Wyvern S.4

The two shafts drive four blades each. A constant-speed unit near 1,200 rpm
moves one blade 60° during a 1/120 s exposure, but only 2.85° during 396 μs.
The same game frame time can correspond to either photograph. All exposure
times below come from the simulated camera, centred on the integrated shaft
phases. The rotor draw does not derive shutter duration from frame rate.

## Technique selection

[Cook, Porter and Carpenter](https://graphics.pixar.com/library/DistributedRayTracing/paper.pdf)
describe the visibility and illumination samples a physical shutter requires.
The [higher-order rasterization analysis](https://fileadmin.cs.lth.se/graphics/research/papers/2013/highorder/)
shows why straight paths between shutter endpoints fail for fast rotation.
[Shkurko et al.](https://www.cemyuksel.com/research/papers/time_interval_ray_tracing_for_motion_blur.pdf)
carry intervals of ray visibility through occlusion. Their
[helicopter rotor examples](https://www.cemyuksel.com/research/papers/time_interval_ray_tracing_for_motion_blur-supplemental.pdf)
are especially relevant. [Fast Analytical Motion Blur with Transparency](https://research.chalmers.se/publication/523523/file/523523_Fulltext.pdf)
computes and resolves moving triangle intervals on the GPU. The more general
[SIGGRAPH 2025 reservoir splatting work](https://research.nvidia.com/labs/rtr/publication/liu2025splatting/)
supports splatting path samples at several exposure times. This raster engine
has neither path reservoirs nor spare per-pixel lists, and the propellers have
more structure than a general deforming object.

The design here uses the exact circular trajectory. Viewed in a rotating
blade's cylindrical frame, a point has fixed radius and axial coordinate.
Its angle decreases linearly in time. A section through the original 3D
triangles gives a range of offsets in azimuth, including sweep, thickness
and the root socket. Transforming the range by the local ray azimuth gives
a periodic interval of possible times. The geometry is approximated only
while sampling the section and finding its projected angular extrema.
The time integral of each resulting interval uses a closed form.

[Time-Continuous Quasi-Monte Carlo Ray Tracing](https://fileadmin.cs.lth.se/graphics/research/papers/2016/timecont_rt/motion_rt_sub.pdf)
separates visibility intervals from shading samples.
[Adaptive supersampling](https://www.jcgt.org/published/0002/01/01/)
and [cone-traced edge reconstruction](https://pubmed.ncbi.nlm.nih.gov/38096100/)
also concentrate expensive shading where the geometry requires it. This
application has a particularly simple footprint test. An oblique or
distant projected blade may be narrower than a pixel, while its response
to the sun can change rapidly within the part of the shutter it occupies.
Visibility is integrated first. Two surface evaluations then share
weather, terrain and shadow terms.

## Coupled exposure

Measure angular time on the front rotor with zero at the centre of exposure.
The period P is π/2 and the shutter width is |rpm| π Δt / 30. A stationary
surface point at angle θ, in a row of handedness s, receives the same blade
every period. Its signed crossing angle is s(θ − φ) − g, where φ is that
row's centre phase and g its local positive-handed blade offset. For a band
of width w starting at a, the primitive at angle t is

    u = t − a
    F(t) = floor(u / P) w + min(w, u mod P)

The covered fraction is [F(T/2) − F(−T/2)] / T. When the rows overlap at a
pixel, their visibilities are correlated. Rotate the near interval into
the far interval's period. Its intersection has at most two parts. The far
draw uses (far − both) / (1 − near), letting ordinary back-to-front blending
produce the correct visible far duration and remaining background fraction.
The depth channel in HDR remains intact for camera reprojection.

The visible part also needs a first moment. Subtract the near interval
from one far period, leaving at most two visible subintervals. Each
subinterval [a,b] contributes length b − a and first moment
(b − a)(b + a)/2 per complete period. Clipping these expressions at
the shutter endpoints accounts for partial periods. The ratio gives
the mean *local* phase at which the surface can be seen. With an open
shutter and aligned blades, using the entire far chord for shading
would count parts that were always hidden.

For shadows the two rows share a shutter sample at each light-map texel.
The stratum stays fixed in light space as the aircraft moves, and the normal
aircraft PCF resolves it. This is a fixed-budget application of the
[stochastic transparency principle](https://research.nvidia.com/publication/2011-08_stochastic-transparency).
[Conservative fragment depth](https://docs.vulkan.org/guide/latest/depth.html)
permits testing a swept volume against existing opaque surfaces before
refining its depth with a ray intersection.

## Geometry and light transport

`engine/rotorview.cpp` reads the blade index range of the actual aircraft
model at creation. All four forward blades are identical and the rear row
has opposite handedness. A sweep through the forward +Z blade intersects
the edges of active triangles with a coaxial cylinder. Solving this
quadratic matters at the thick socket. Adjacent triangles share the
edge intersection. A 256-entry direct-mapped cache uses both vertex
indices and the column, so conflicts cause recomputation only. The
measured section supplies one 448 × 196 RGBA16 SNORM texture with
bilinear interpolation. C++ and GLSL share its layout through
`engine/rotorview.inc`.

| Rows | Stored quantities |
| --- | --- |
| 0 | Axial limits in metres and angular limits in radians |
| 1–49 | Angular limits and axial normal components at relative axial height |
| 50–98 | Extremal projected offsets and corresponding heights for transverse slopes −2 to 2 |
| 99–147 | Tangential and radial components of both surface normals |
| 148–195 | Near and far projected normals, 25 slopes in tiles of 32 radii × 24 chord positions |

The unoccupied origin in row 1 stores a local cone fit to each spinner.
The triangle sweep also measures the maximum axial excursion, radius and
tangential distance. The pass pushes these bounds, actual row positions
and inverse target height in a private copy of the 128-byte aircraft
state. It allocates no per-frame CPU memory, vertex data or render target.
There is one draw per active aircraft shadow map and one in the existing
linear HDR scope. Each emits two instances of 192 vertices, with
degenerates after the first 36 on the short-exposure path. RPM zero
keeps the original opaque mesh and its shadow.

For a short shutter and a view near the shaft direction the vertex
shader projects each conservative blade sector onto the nearest plane.
Each blade owns its own quadrant, so overlapping proxies cannot double
its opacity. Other directions and longer exposures use the complete
16-sided swept prism. A footprint bound in metres expands this geometry
at a distance. In reversed Z both shaders may only reduce the rasterized
depth. Colour uses standard source-alpha blending with depth writes
disabled. The blade rows still sort and depth-test against the airframe.

For a shaft-normal intercept of radius r and transverse slope b, each
section has extremal values of g − b y/r and associated heights y. A
second pair of table lookups refines the radius and transverse slope at
each height, correcting the parallax of the pitched foil. At grazing
incidence or high radial shear the ray is clipped against the swept
cylinder, axial limits, solid spinner and sampled section profile. Nine
nonuniform samples enclose its angular interval. The angle stays
unwrapped along the chord. A trapezoidal convolution integrates both
pixel and shutter support over narrow intervals. A projected footprint
above 55 mm uses four rotated subpixel rays. If the pixel itself spans
more than 100 mm, a 4 × 4 grid samples the radial profile, and each
cell retains its own angular integration. For those coarse pixels at
moderate viewing angles the measured spinner radius clips the direct
projection. Narrower views still intersect the local cone.

The yellow paint boundary is a radial cylinder. Intersecting both sides
with the ray splits the phase interval at the paint edges. Recovering a
normal from the mean phase by an inverse solve proved ill-conditioned
near the leading edge and caused narrow flashes of reflected sunlight.
Instead the generator projects the original contour for each slope and
intersects each projected chord position with the two visible faces.
The stored pair is ((nₜ − b nᵧ)/√(1 + b²), nᵣ). The facing sign recovers
the remaining normal component. Two bilinear lookups interpolate the
adjacent slopes. The socket and grazing cases retain one bounded Newton
correction using the angular residual.

The two Gauss–Legendre nodes are placed at the mean visible phase plus
and minus the equivalent half-span divided by √3. Disjoint visibility
is approximated by a symmetric interval clipped to the actual blade
bounds. For each node the shader evaluates the airframe's GGX function
and reflected environment. Both share the cloud, terrain and shadow
lookup, diffuse irradiance and integrated paint weight.

## Shadows

The single-depth map stores the nearest blocker at one exposure time
per texel, shared by both blade rows. The design follows
[stochastic transparency](https://enderton.org/eric/pub/stochtransp-tvcg.pdf)
with a fixed light-space sequence. A [deep shadow map](https://onlinelibrary.wiley.com/doi/full/10.1111/cgf.70178)
can retain multiple blockers at the cost of more storage and traversal.
Here the moving parts share the aircraft's depth texture. The
[FAST](https://arxiv.org/abs/2310.15364) and
[importance-sampled FAST](https://jcgt.org/published/0014/01/08/paper.pdf)
work motivates adapting the sampling sequence to the actual reconstruction
filter. This implementation searches a two-integer lattice offline.

For a shutter interval with uniform start and length on a circle, the
error covariance of two binary samples at circular separation d is
1/6 − d(1 − d). The `rotorview-shadow` test sums that covariance against
the filter autocorrelations. It searches 128 × 128 coefficient pairs
for rank ((115 x + 81 y) mod 257). Each stratum is sampled at its
midpoint. The search objective weights 3 × 3 interpolation by 70%,
5 × 5 by 24% and a mixture of ordinary and terrain gathers by 6%.
These are design weights. No reference photograph is used in the fit.
Predicted 3 × 3 interval RMS falls from 0.06329 with 4 × 4 Bayer to
0.04109. A single bilinear gather improves from 0.23150 to 0.21752.
Some terrain kernel widths regress, e.g. 0.08092 to 0.09505 at one texel.

The receiver helper in `shaders/rotorview-pcf.glsl` activates only
inside a projected bound on the swept assembly and above three texels
of root travel. It reconstructs the axial coordinate of each candidate
blocker from light-space position and depth. Four gathers produce a
continuously translated 3 × 3 probability filter. The local quartet
still estimates static visibility conditional on seeing through the
moving layers. If there are too few clear taps, use the whole footprint.
The transition is complete by six texels of travel. Both the main
map and the tighter cockpit projection use local physical texel size.
For a sun-facing blade itself, the shadow query starts after exiting
its swept sector, clipped at the spinner. This prevents a different
time sample of the same convex foil from falsely shadowing it.

## Numerical reference

The supplied landscape photographs contain no Wyvern propeller. A
pixel-wise blade comparison therefore uses the same three-dimensional
game mesh, directly rotated and rasterized with a depth test at many
separate shutter instants. This tests the finite-shutter approximation.
Historical shape data and its uncertainties belong to the
[airframe model](../wyvern/README.md). Camera shutter options are
illustrated by [GoPro's MAX manual](https://gopro.com/content/dam/help/max/manuals/MAX_UM_ENG_REVB.pdf)
and [its ND filter guide](https://gopro.com/en/us/shop/mounts-accessories/smart-motion-blur-nd-filter/AENDF-001.html).

The independent GPU reference uses Hammersley samples in time and both
pixel axes. Every batch renders 256 individual 256² views with the actual
eight foils, sockets and a common capped 415 mm radius occluding shaft.
The two-sided triangles use the nearest depth. A diagnostic variant of
the production shader writes front-row coverage, rear-row coverage and
yellow-paint coverage to separate channels. A second mode compares
integrated encoded normal vectors. A third compares the sun cosine,
the direct GGX response scaled by four and clamped to the reference
buffer's range, and the angular part of Schlick's Fresnel term. This
probes the illuminated surface before shadows or postprocessing.
Tests check finite values, bounds,
integrated area, row ordering, paint and preservation of an HDR alpha
sentinel. A separate GPU test exercises the periodic primitive and
correlated overlap against explicitly clipped double-precision
intervals. Its largest three-component error over 16,384 cases was
0.0000478 on the RTX 4060 Laptop GPU. For visible lengths above 0.0005
radians and bands narrower than one period, the maximum discrepancy
in the conditional mean was 0.0000113 radians.

In the table each error is a sum of absolute pixel differences divided
by the corresponding integrated reference area. Rows L1 sums the errors
of the two row channels before normalizing. Bias is signed relative area.
The reference uses 1,024 samples per pixel. Each camera is aimed at the
shaft to stress blade coverage. All examples use 1,200 rpm except
near rest (0.1 rpm), slow (75 rpm) and multiple (1,230 rpm).

| Pose | Shutter | Bias | Coverage L1 | Rows L1 | Tip L1 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Axial | 396 μs | −0.17% | 0.72% | 0.74% | 3.55% |
| Overlapping blades | 396 μs | +0.03% | 0.79% | 0.91% | 3.78% |
| Aft | 125 μs | −0.15% | 0.68% | 0.69% | 2.78% |
| Pilot | 396 μs | −0.17% | 0.69% | 0.69% | 3.13% |
| Fin | 396 μs | −0.16% | 0.92% | 1.08% | 3.30% |
| Port | 396 μs | −0.59% | 1.34% | 1.40% | 6.03% |
| Oblique | 396 μs | −0.97% | 1.65% | 1.80% | 7.21% |
| Profile | 396 μs | −0.55% | 1.50% | 1.50% | 5.25% |
| Between rows | 396 μs | −0.21% | 1.39% | 1.39% | 7.10% |
| Slow | 396 μs | −0.08% | 0.65% | 0.86% | 4.73% |
| Near rest | 125 μs | −0.08% | 0.69% | 0.90% | 5.03% |
| Axial | 1/120 s | −0.05% | 1.03% | 1.23% | 4.79% |
| Pilot | 1/120 s | −0.21% | 1.07% | 1.30% | 4.00% |
| Port | 1/120 s | −0.55% | 1.35% | 1.57% | 6.55% |
| Complete blade period | 1/80 s | −0.11% | 1.03% | 1.38% | 5.11% |
| Multiple blade periods | 1/60 s | −0.34% | 1.20% | 1.53% | 6.08% |
| Almost edge on | 1/120 s | −0.24% | 0.99% | 0.99% | 7.62% |
| Crossing phase wrap | 1/120 s | +0.25% | 2.33% | 2.83% | 9.22% |
| Distant, 31 equivalent pixels | 396 μs | −5.26% | 6.17% | 6.32% | 4.24% |
| Far, 10.4 equivalent pixels | 396 μs | −7.05% | 7.71% | 7.94% | 2.98% |
| Tiny, 3.4 equivalent pixels | 396 μs | −1.19% | 4.21% | 4.29% | 4.30% |
| Oblique, 8.1 equivalent pixels | 396 μs | −2.66% | 10.56% | 10.77% | 3.49% |

Reference density matters. At only 256 samples per pixel the axial
1/120 s coverage error was 2.04% in an earlier run. The tip denominator
is floored at one pixel for subpixel painted areas. Error at one pixel
can still reach unity where a single opaque shaft sample clips a partially
covered root. Within 600 mm of either hub, the pilot view accumulates
69.4% of all absolute coverage error. The solver approximates each
intersected section by its outer interval and each projected chord by a
single connected interval. Open joints and hidden disjoint surfaces violate
that assumption. The comparison exposed an uncapped sleeve on the original
blade model. Closing it around the root lowered the 1,024-sample
between-row error from 3.10% to 1.50% before other refinements.
A second discrepancy came from long grazing rays jumping over much
of the tapered tip. Quadratic spacing near both cylinder crossings
reduced the profile tip error from 15.67% to 5.25%, and the between-row
tip error from 15.45% to 7.10%, at the same sample count. Both RTX
and Radeon passed all 22 poses with Vulkan validation, using 1,024
and 256 reference samples respectively.

A 512-sample comparison on the same early geometry measured the projected
normal field and two shading nodes against the previous single inverse
solve. Integrated response error fell from 0.0320 to 0.0206 on axis,
0.0244 to 0.0190 at the eye and 0.0516 to 0.0353 at the port mount at
1/120 s. Gains were small at grazing incidence. The table below reports
the current 1,024-sample runs. Both columns sum Euclidean differences of
coverage-weighted three-component vectors and divide by equivalent blade
pixels. Normal encoding is 0.5 + 0.5 N. The response diagnostic is
defined in `research/rotorview/response.glsl`.

| View | Encoded normal L1 | Response L1 |
| --- | ---: | ---: |
| Axial | 0.02133 | 0.02024 |
| Pilot | 0.01789 | 0.01819 |
| Fin | 0.02026 | 0.02028 |
| Port | 0.03538 | 0.03164 |
| Between rows | 0.11221 | 0.09536 |
| Axial 1/120 s | 0.02267 | 0.02012 |
| Pilot 1/120 s | 0.01996 | 0.02067 |
| Port 1/120 s | 0.03513 | 0.03139 |
| Tiny | 0.04118 | 0.04468 |

The shadow test uses a receiver 3 m behind the assembly, normal to the
sun. It compares a plain bilinear depth comparison with the moving
blocker filter on a 4.5 m square. Directions follow the camera positions
above. The 1,024-sample reference uses the same opaque shaft. RMS is
over the full plane. The last column normalizes the filtered absolute
error by the integrated shadow area. Bright exposures below the travel
threshold retain the original comparison.

| Direction | 2 × 2 RMS | Filtered RMS | Filtered area L1 |
| --- | ---: | ---: | ---: |
| Axial | 0.05934 | 0.05934 | 0.0970 |
| Port | 0.04579 | 0.04579 | 0.0728 |
| Axial 1/120 s | 0.16623 | 0.03964 | 0.1755 |
| Pilot 1/120 s | 0.15674 | 0.03708 | 0.1739 |
| Port 1/120 s | 0.12195 | 0.03074 | 0.1378 |
| Almost edge on 1/120 s | 0.04012 | 0.01544 | 0.0311 |
| Multiple periods | 0.14951 | 0.04267 | 0.2018 |

## Performance

Isolated 1,920 × 1,080 Vulkan timestamps on a GeForce RTX 4060 Laptop
GPU, 30 warmup and 384 measured frames, vertical FOV 60.44°. Every camera
points at the shaft. There is an opaque spindle, with constant lighting
textures and no surrounding airframe or terrain. Each case rotates the
two rows by opposing angles each frame. Except for the wide shutter,
the exposure is 396 μs. The distant timing camera is 285 m from the hub.
Times are median, p95 and p99 in milliseconds. Clocks were free to vary.
These figures describe the isolated work in this harness.

| Camera | Draw | Cast, 1536² D16 |
| --- | --- | --- |
| Pilot | 0.0471 / 0.0502 / 0.0573 | 0.0102 / 0.0113 / 0.0123 |
| Fin | 0.0184 / 0.0205 / 0.0215 | 0.0102 / 0.0113 / 0.0113 |
| Port | 0.0328 / 0.0348 / 0.0369 | 0.0102 / 0.0113 / 0.0123 |
| Between rows | 0.0512 / 0.0532 / 0.0553 | 0.0102 / 0.0123 / 0.0123 |
| Axial 1/120 s | 0.1812 / 0.1946 / 0.2079 | 0.0287 / 0.0307 / 0.0317 |
| Distant | 0.0348 / 0.0379 / 0.0389 | 0.0123 / 0.0133 / 0.0143 |

The same harness on Radeon 780M Graphics with RADV, 96 measured frames.

| Camera | Draw | Cast, 1536² D16 |
| --- | --- | --- |
| Pilot | 0.2420 / 0.3025 / 0.3128 | 0.0490 / 0.0723 / 0.0742 |
| Fin | 0.0494 / 0.0584 / 0.0610 | 0.0299 / 0.0440 / 0.0458 |
| Port | 0.0747 / 0.0849 / 0.0912 | 0.0238 / 0.0428 / 0.0464 |
| Between rows | 0.1036 / 0.1259 / 0.1289 | 0.0192 / 0.0383 / 0.0403 |
| Axial 1/120 s | 0.3357 / 0.3594 / 0.3640 | 0.0496 / 0.0673 / 0.0709 |
| Distant | 0.0002 / 0.0321 / 0.0327 | 0.0186 / 0.0199 / 0.0205 |

The `scoped` mode places timestamps immediately after the stationary
shaft and the moving rows in each rendering scope. Cast excludes the
depth attachment transition. Draw includes the end of HDR rendering.
The test records shaft casts, shaft draws and depth transitions separately.
The distant Radeon draw has a near-zero median beside a 0.0347 ms median
for the preceding shaft draw. Those timestamps do not reliably separate
the two costs in this case.
`time` isolates the complete caster scope without the shaft. `empty`
measures the attachment operations alone. Workload scheduling can cause
large tails. In one earlier RTX run, the final depth transition alone
reached 1.53 ms at p99 on the wide shutter. Its median was 0.001 ms.
The cause was not isolated.

A separate trial covers the 2048² D16 cockpit map at 7× magnification.
The orthographic receiver spans that map. The two light directions
are proportional to (0, 6, 0.24) and (0.35, 6, 1.55) in body axes.
The low axial light produces a large projected overlap. The camera
must be inside the cockpit for this additional draw in the game.
The table combines 1,024-sample shadow comparisons with 128-frame RTX
timestamps. The clear direction (4, 5, 3) had negligible cast time.

| Sun | Shutter | 2 × 2 RMS | Filtered RMS | Cast, p50 / p95 / p99 ms |
| --- | ---: | ---: | ---: | --- |
| Axial | 396 μs | 0.03662 | 0.01479 | 0.0399 / 0.0420 / 0.0420 |
| Partial | 396 μs | 0.02518 | 0.00796 | 0.0256 / 0.0297 / 0.0297 |
| Axial | 1/120 s | 0.12284 | 0.03805 | 0.1812 / 0.3625 / 0.5786 |
| Partial | 1/120 s | 0.07534 | 0.02461 | 0.0758 / 0.0768 / 0.1034 |

When the axial light cosine exceeds 0.95 and the maximum shear
through half the blade thickness is within 35% of the root sweep,
the caster needs a single projected-support lookup. In paired 80-frame
trials that reduced the low axial light median from 0.1055 to 0.0399 ms
at 396 μs and from 0.3932 to 0.1812 ms at 1/120 s. Across eight cockpit
tests at 768 shutter samples, filtered RMS changed by at most 0.00005.
A wider shear threshold regressed the raised-sun case from 0.01289
to 0.01422 RMS.

The pilot median in development fell from 0.1362 ms with marching
over the entire prism to 0.1044 ms with projected support and 0.0604 ms
with short-exposure geometry. These were separate runs during shader
development. A distant 8 × 8 grid reduced L1 at 3.4 equivalent pixels
to 1.38% but took 0.2611 ms median for the 285 m timing camera. Only a
few fragments were active on that path. The current 4 × 4 grid instead
uses precomputed projected support at moderate slopes.

On one pinned Ryzen 7 7840HS logical CPU the deterministic section
generator took 3.3218 / 3.8132 / 4.4373 ms over 61 runs
on the 133,624-vertex aircraft snapshot. The table consumes 702,464 bytes before
image tiling and allocation alignment. Estimated transient CPU storage
including output is 884,768 bytes. This counts the reserved vectors,
column, projected field and edge cache. It excludes allocator overhead,
the source mesh, driver work and upload staging. Streaming the columns
replaced a development build with about 4.04 MB of storage. Adding the
shared-edge cache reduced an intermediate 448 × 148 generator from
3.77 to 2.63 ms with byte-identical output. The current projected normal
field occupies another 172,032 bytes in the same texture. The two
4096² images in the reference harness alone occupy 128 MiB.

## Limits

The shutter is global and the angular speed is constant during an
exposure. Pitch follows the original static blade geometry. Flight,
camera and background motion within an exposure are outside the rotor
integral. [Electronic rolling shutters can visibly bend a rotating propeller](https://onlinelibrary.wiley.com/doi/10.1155/2018/1037083).
A calibrated sensor readout time would be needed for that effect.
The overlap integral tests exact temporal bands on one ray. At finite
pixel width, joint exposure uses a variance-equivalent box, and the
per-row shutter integral takes over when combined support exceeds one
period. The moving surface retains background depth for reprojection.
Shadows estimate a probability over neighbouring samples. They can
retain grain, especially at crossing blades and contact boundaries.

## Reproducing the measurements

Run from the project root with the usual dependencies and terrain
available. The diagnostic targets live in a separate make fragment.
Each reference batch is 256 shutter and spatial samples. The standalone
harness defaults to a 1024² D32 map for comparison. The environment
setting below selects the game's 1536² D16 main map. The focus run uses
the 2048² D16 cockpit map.

```bash
b=build-rotorview
make -s -j2 -f Makefile -f research/rotorview/lab.mk BUILD=$b \
    $b/{rotorview,rotorview-cost,rotorview-shadow,wyvern-shot}
export ROTOR_TEST_D16=1
tools/validate $b/rotorview all 4
$b/rotorview normals 4
$b/rotorview response 4
$b/rotorview shadow 4
$b/rotorview focus-shadow 4
$b/rotorview scoped 384
$b/rotorview time 384
$b/rotorview empty 96
$b/rotorview focus 128
taskset -c 14 $b/rotorview-cost
$b/rotorview-shadow
tools/validate $b/wyvern-shot $b/prop.png prop 2
FLY_GPU=AMD tools/validate $b/rotorview all 1
FLY_GPU=AMD $b/rotorview scoped 96
```

The CPU pin and AMD commands assume this workstation's topology. The
integrated image uses terrain adapted from © Kartverket under CC BY 4.0,
as documented in [the terrain sources](../../assets/SOURCES.md).

## Scanning both propellers

With F4 enabled we apply the [horizontal timing gradient](../traveler/rotor.md)
measured from the other aircraft to **both** rows of the Wyvern. Both
rotations, the overlap subtraction, and the surface normal use one exposure
centre for a ray. Within the shutter the two rows travel in opposite
directions. For compact distant draws, enlarge the angular bounds using
the distance to the hub in the scaled norm of the lens projection. Fall
back to the full swept prism when this bound gets too wide.

```sh
make -f Makefile -f research/rotorview/lab.mk build/rotorview
tools/validate build/rotorview scan 10
tools/validate build/rotorview all 1
```

The independent mesh render covers the entire time from the first pixel
opening to the last one closing. The oracle weights each instantaneous
image by its intersection with each pixel's exposure interval. With 2,560
samples on RADV the normalized area L1 errors were 1.19% axial, 1.36% pilot,
1.75% port, 1.80% oblique, 1.00% pilot with a longer exposure and 8.42% for
a distant view covering only 30 pixels. At that distance over half the error
is near the spinner, where the subpixel mask of the opaque shaft matters.
On an RTX 4060 Laptop GPU the 1440p cockpit recording route took 0.030 ms
for both rotors versus 0.020 ms before readout (two 360-frame runs each,
alternating order). The reference mesh integration runs only in the probe.
