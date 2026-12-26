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
pixel and shutter support over narrow intervals. Extremely oblique or
small projections use four or sixteen rotated subpixel rays.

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
| Axial | 396 μs | −0.17% | 0.72% | 0.74% | 3.56% |
| Overlapping blades | 396 μs | +0.03% | 0.79% | 0.91% | 3.75% |
| Aft | 125 μs | −0.14% | 0.68% | 0.69% | 2.80% |
| Pilot | 396 μs | −0.17% | 0.69% | 0.69% | 3.14% |
| Fin | 396 μs | −0.16% | 0.92% | 1.08% | 3.35% |
| Port | 396 μs | −0.13% | 1.76% | 1.83% | 6.15% |
| Between rows, edge on | 396 μs | +1.34% | 3.10% | 3.10% | 15.45% |
| Slow | 396 μs | −0.08% | 0.65% | 0.86% | 4.71% |
| Axial | 1/120 s | −0.05% | 1.03% | 1.23% | 4.81% |
| Pilot | 1/120 s | −0.20% | 1.07% | 1.30% | 4.02% |
| Port | 1/120 s | −0.19% | 1.66% | 1.88% | 6.56% |
| Complete blade period | 1/80 s | −0.11% | 1.03% | 1.38% | 5.11% |
| Multiple blade periods | 1/60 s | −0.22% | 1.30% | 1.64% | 6.10% |
| Almost edge on | 1/120 s | +1.16% | 2.30% | 2.30% | 15.06% |
| Distant, 31 equivalent blade pixels | 396 μs | −5.40% | 8.33% | 9.62% | 11.96% |

Reference density matters. At only 256 samples per pixel axial
1/120 s coverage error was 2.04%. All 17 poses passed on the RTX and
on Radeon 780M Graphics using RADV at 256 samples. Integrated normal
vector L1 for the 1,024 sample run was 0.0226 pilot, 0.0241 fin, 0.0362
port and 0.1158 between rows. These values include coverage error. The
vector encoding is 0.5 + 0.5 N, weighted by visible duration and
normalized by equivalent blade pixels.

## Performance

Isolated 1,920 × 1,080 Vulkan timestamps on a GeForce RTX 4060 Laptop
GPU, 30 warmup and 128 measured frames, vertical FOV 60.44°. The camera
is aimed at the assembly with no airframe or terrain to reject fragments.
Lighting uses constant textures. The numbers include pass setup and
attachment transitions in the standalone harness. They exclude the rest
of the game and cannot predict full-frame FPS. The GPU clock was not
fixed. Times are median, p95 and p99 in milliseconds.

| Camera | Draw | Cast, 1024² D32 |
| --- | --- | --- |
| Pilot | 0.0532 / 0.0553 / 0.0553 | 0.0133 / 0.0154 / 0.0338 |
| Fin | 0.0215 / 0.0236 / 0.0246 | 0.0133 / 0.0154 / 0.0164 |
| Port | 0.0348 / 0.0358 / 0.0369 | 0.0133 / 0.0143 / 0.0154 |
| Between rows | 0.0420 / 0.0440 / 0.0440 | 0.0133 / 0.0143 / 0.0154 |
| Axial 1/120 s | 0.1249 / 0.1270 / 0.1444 | 0.0205 / 0.0215 / 0.0225 |

The pilot median in development fell from 0.1362 ms with ray marching
over the entire prism to 0.1044 ms with projected support and 0.0604 ms
with short-exposure geometry. These were separate runs during shader
development. The final grazing case costs more than the early 0.0338 ms
version because it now resolves thin projections with multiple rays.

On one pinned Ryzen 7 7840HS logical CPU the deterministic section
generator took 4.27 / 4.69 / 5.28 ms over 61 runs on the 112,987-vertex
airframe snapshot. The table consumes 530,432 bytes before image tiling
and allocation alignment. Estimated CPU scratch including that output
is 676,016 bytes during the one-time build. The original implementation
materialized all columns at once and used about 4.04 MB of scratch.
Texture upload, driver compilation, pipeline caches and the pre-existing
airframe geometry are outside that CPU measurement. The test-only 4096²
reference sheet and its depth buffer occupy a further 128 MiB.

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
