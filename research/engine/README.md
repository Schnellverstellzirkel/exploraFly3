# Flight engine notebook

These are small, independently testable decisions. Links describe the baselines.
Measured changes apply to this code on the test machine. They do not establish a
new best result across engines.

## 01 · Can an offscreen frame get back to the CPU intact?

[Khronos dynamic rendering](https://docs.vulkan.org/samples/latest/samples/extensions/dynamic_rendering/README.html)
and the [synchronization examples](https://docs.vulkan.org/guide/latest/synchronization_examples.html)
give the attachment and memory dependencies. Vulkan 1.3 covers both the laptop
GPUs. A single graphics and compute queue keeps image ownership simple.
Staging uses coherent host memory, preferring a cached heap for reads.
The color attachment changes to transfer source, then a copy-to-host barrier
precedes the completion wait. No visible surface or presentation is required.

`tests/readback.cpp` uses an odd row width, three different clears and the same
two allocations. Every one of 6,224,052 bytes matched on **each** of the
RTX 4060 Laptop, Radeon 780M and llvmpipe with Khronos validation enabled.
Run `FLY_GPU=780M tools/validate build/readback` to select the integrated GPU.
`Gpu::finish` is synchronous and reserved for setup and tests.

## 02 · Which way does one pixel look?

[PBRT 4e, projective cameras](https://www.pbr-book.org/4ed/Cameras_and_Film/Projective_Camera_Models)
and [NVIDIA, perspective depth](https://developer.nvidia.com/blog/visualizing-depth-precision/)
motivate a pinhole camera with infinite reversed depth. Here the inverse and
forward transforms share 48 bytes. Basis vectors carry horizontal and vertical
half-angle tangents and the near distance. A ray is a linear combination of
the basis, normalized. Clip W is forward distance. Clip Z is the near distance.
The camera can bank through any orientation and the ray needs no matrix inverse.
An explicit basis keeps roll defined even when looking straight up.

`tests/lens.cpp` narrows the relative position and basis to the shader format,
then checks the transforms in double arithmetic. At 2,160 lines, aspects
0.5–3.56, depths 0.101 m to 1,000 km and eye near (489, −487) km,
maximum round-trip error was 0.001035 px. This is a CPU geometry check.
Final float shader arithmetic, pixel sampling and depth tests are separate.

## 03 · How much direct light reaches a point?

[Bruneton's distance and tangent mapping](https://ebruneton.github.io/precomputed_atmospheric_scattering/atmosphere/functions.glsl)
allocates texture space near grazing angles. The atmospheric profiles follow
[Hillaire, §4](https://sebh.github.io/publications/egsr2020.pdf) with an
Earth-like radius of 6,371 km, a lid at 96 km and a clear-air aerosol extinction
of 0.00444/km. These RGB coefficients approximate a spectrum. The solar disc
is not part of this test.

Split each chord at the tangent. On each monotone leg integrate the linear
ozone tent analytically and use 16-point Gauss–Legendre quadrature for each
exponential density, dropping the tail above 22 scale heights. This avoids
spending samples above almost all the aerosols. On the 3,589 directions in
`tests/sun.cpp`, the maximum absolute channel difference from a 4,096-step
midpoint reference was 0.002956 with 40 uniform steps and 0.000000301 with
the split integral. The latter is close to the reference's own error.
After bilinear interpolation it was 0.004052 at 256×64 and 0.002722 at
128×128 with the same storage. A denser 129×257 sweep against the split
integral gave 0.00544 and 0.00381 respectively, hence the square table.
Build time was about 5–7 ms on the reserved core. Only the table is needed
during rendering.

## 04 · How much secondary light is available?

Follow the isotropic transfer approximation in
[Hillaire, §5.5](https://sebh.github.io/publications/egsr2020.pdf). It sums
a geometric series of scattering orders. For a fixed observation altitude
we share all viewing geometry, opacity and feedback factors between *all*
sun directions. Split the directional integration at the planet limb,
use a squared spacing on either side, and fold azimuth using reflection
symmetry. The 40×24 table samples more densely at low sun and low altitude.
Ground albedo is a constant 0.18. Local mountain and cloud visibility are
absent from this approximation.

`tests/scatter.cpp` uses 8 elevation samples per side, 3 azimuths and 20
intervals per ray, then compares every texel against 24, 7 and 60.
Mean RGB distance 0.000105, maximum 0.000271 per unit irradiance. About
11 ms once at startup. This tests quadrature convergence within the model.

## 05 · Do GPU texture reads agree with the reference?

Upload to device-local images via coherent staging, following the
[Khronos image transfer guide](https://docs.vulkan.org/tutorial/latest/06_Texture_mapping/00_Images.html).
Our logical [0,1] interval runs between the centres of the end texels.
`tests/sampling.cpp` uses compute shaders to sample 8,192 pairs, including
points inside Earth's shadow. Both GPUs had maximum RGB distances at or
below 0.000161 for sunlight and 0.00000691 for the indirect contribution,
including coordinate and filtering error. Descriptors are set up once.

## 06 · Where should sky rays go?

[Hillaire, §5.3](https://sebh.github.io/publications/egsr2020.pdf) describes
warping a horizon-aligned table. Mirror directions about the solar plane,
then map azimuth with half the chord between unit horizontal directions.
Each hemisphere gets half of the 96 rows, measured relative to the dip
of the horizon. The 128 columns describe the *entire* azimuth. Sample
altitude from a rationalized difference of radii to avoid subtracting
two almost-equal 6,371 km terms in shader floats. Rayleigh and
[Cornette–Shanks phase functions](https://ebruneton.github.io/precomputed_atmospheric_scattering/atmosphere/functions.glsl)
are applied to direct light. The computed indirect source is isotropic.

## 07 · Can a small solar disc survive a coarse sky grid?

Resolve the disc separately per pixel and distribute 0.9% of its energy
to an analytic glare term. Unlike [full-image convolution bloom](https://dev.epicgames.com/documentation/en-us/unreal-engine/bloom-in-unreal-engine),
this term describes a distant point source only. The halo is normalized
on the unit sphere using the squared chord as a variable. It is an artistic
approximation to lens glare. The temporary reference view uses a fixed
exposure and simple per-channel shoulder, plus sub-level dithering.

For [this 1,540 m test at 2.4° solar elevation](../../work/frames/01-first-light.png),
the mean absolute difference between 32 and 512 integration intervals was
0.0364 code levels on the 8-bit image, maximum 1. This one view doesn't
establish accuracy for all sun conditions. Reproduce with
`build/horizon output.png 2.4 32`.

## 08 · Do adjacent elevations represent the same locations?

The two [DTM 10 surveys ©Kartverket](../../assets/SOURCES.md) use ETRS89
UTM 32, 10 m [PixelIsPoint grids](https://gdal.org/en/stable/development/rfc/rfc33_gtiff_pixelispoint.html).
Their northwestern samples sit at (349795, 6900205) and (399800, 6900200) m.
Resample both on integral multiples of 10 m before comparing. Mean
disagreement over the full overlap was 0.627 m. Shifting by one cell in any
cardinal direction increased it to at least 3.4 m. Even aligned, the
cropped overlap had a 104.925 m peak difference on a cliff.

## 09 · How do we avoid inventing a ledge at that join?

[Gallant, Stitching fine resolution DEMs](https://mssanz.org.au/modsim09/F13/gallant.pdf)
and [USGS adaptive DEM fusion](https://www.usgs.gov/apps/coastalsciencenavigator/productdetails.html?id=59)
motivate adapting the transition to the data. Here is a small minimax
construction for the slope added **by the blend weights**. It cannot
determine which survey is more accurate.

Let A and B be the aligned samples. For an edge uv let
`g = max(|B−A| at u, |B−A| at v)`. The extra variation introduced on
this edge by a varying blend weight f is bounded by `g |f(u)−f(v)|`.
Use edge cost `c = 1/(0.5 + g)` (0.5 m floor) on the 4-neighbour grid.
Compute shortest distances L and R from the left and right columns.
Set `f = L/(L+R)`. Thus f is zero on the left and one on the right.

Let D be the shortest cost between columns. Each distance changes by at most
c across an edge. Writing out the difference of the fractions gives
`|Δf| ≤ c / min(L+R) ≤ c/D`. Summing the changes along a shortest path
shows every blend must have `max(|Δf|/c) ≥ 1/D`. This solves the discrete
regularized worst-edge problem. The corresponding bound on added slope
is `1/(10D)` for the 10 m grid. It makes no claim about the full slope of
the resulting terrain, diagonal edges or visibility.

`tools/dtm` checked 331,735 edges of the 41×4096 overlap, both directions.

| Weights | RMS added slope bound | Peak added slope bound |
|---|---:|---:|
| smoothstep across 400 m | 0.003452 | 0.257699 |
| weighted distance ratio | 0.002364 | 0.050958 |

The global analytic cap was 0.051254 m/m. Both shortest-path passes run
offline. Only the resulting samples are needed by the game.

## 10 · What happens at a region edge?

[Reshaping noise into islands](https://www.redblobgames.com/maps/terrain-from-noise/islands.html)
suggests blending an elevation field with a distance function. Here a distorted
fourth-power contour sinks the outer belt of the [surveys](../../assets/SOURCES.md)
below the sea. The warp fades away at both ends of that belt. Every border
sample is 112 m below sea level. The interior retains its relief with a
2.5 m shift to avoid grazing the source ocean surface. `tools/coast.cpp`
checked all 16,777,216 heights before quantization to unsigned 16-bit values
in 1/16 m steps. Maximum additional error 31.25 mm. Resulting emergent
sample area 1,180.46 km² and peak 1,849.3 m. These are game dimensions.

## 11 · How small can the elevation file be without further loss?

Compare a byte split, horizontal deltas and the first-order 2-D
[Lorenzo predictor](https://szcompressor.org/SZ3/modules/LorenzoPredictor.html).
For both deltas, fold signed residuals to unsigned, then separate low and high
bytes. Use Zstandard level 6 with a frame checksum in all cases. Payloads for
the first region were 14,656,428, 11,580,939 and **7,027,312 bytes**.
The EFH1 file adds a four-byte format tag. Decode with a rolling vertical
sum and a three-shift horizontal scan over eight samples. SSE2 or scalar,
no runtime AVX-512 requirement.

A captured run took 17.8 ms for decompression and 4.8 ms for the scan.
Full load with allocation, I/O and cleanup took 50 ms with a warm file
cache. Both GCC and Clang reconstructed the quantized input exactly.
`tests/heights.cpp` also exercises all 65,536 possible residuals plus
modular wrap across row boundaries. Regenerate the data using `tools/dtm`.

## 12 · Does the ground have the same height on both processors?

Test 65,536 positions in the [fjord](../../assets/SOURCES.md), half on the
quarter-cell grid, with the island displaced by (480, −405) km. Grid cells
are relative to a whole-sample anchor and the fractional eye is passed
separately. [Vulkan sampling](https://docs.vulkan.org/spec/latest/chapters/textures.html)
can quantize both subtexel positions and results. Fetch a 2×2 footprint
centred on the cell with a gather and evaluate the bilinear weights
explicitly where geometry depends on the result.

| GPU | Fixed filter peak | Explicit peak | Explicit RMS |
|---|---:|---:|---:|
| RTX 4060 Laptop | 128.47 mm | 0.154 mm | 0.018 mm |
| Radeon 780M | 118.92 mm | 0.214 mm | 0.031 mm |

`tests/ground.cpp` also converts the point to eye coordinates and back.
That path peaked at 3.62 mm on AMD. These compare interpolated elevations
at identical inputs. The deviation of a triangle between vertices from
the bilinear surface is a separate issue.

## 13 · Which patches need small triangles?

Compare [geometry clipmaps](https://www.hhoppe.com/gpugcm.pdf),
[CDLOD](https://github.com/fstrugar/CDLOD) and
[decoupled heightfield tessellation](https://www.mdpi.com/3042-6308/2/3/12).
Use one indexed 16×16 patch shape with instanced sample origin, spacing
and collapse radius. It uses standard vertex hardware on both laptop GPUs.

A purely horizontal distance wastes geometry at altitude. Absolute height
ignores a cliff an arm's length away. Use the maximum of horizontal distance
and a frame-wide lower bound on distance to any terrain. The bound is the
nearest distance to the union of 40 m leaf boxes and sea level. Find it
by branch and bound. The minimum over closed boxes is continuous, and
the resulting distance field on the horizontal grid is 1-Lipschitz. It
can over-refine a patch beneath an overflight.

A patch with spacing s collapses between 0.75 Ks and Ks, K ≥ 96.
Its parent spans 32 s. If the parent splits, the distance anywhere
on it is below Ks + 32√2 s, less than 1.5 Ks, the start of collapse
at the parent's level. If a neighbour did not split, its edge is at
least Ks away. Thus fine edges have fully collapsed by the time they
touch an unmorphed coarse edge. The shader ends collapse at 0.9998 Ks
to allow for rounding. This argument assumes a common distance field.

`tests/patches.cpp` compared clearance to an exhaustive search, checked
coverage and checked 116,928 mixed-level boundaries. At K=160 on a
1,600-view CPU sweep the mean was 337 visible patches and 8.7 µs for
clearance and selection, on CPU 14. Building the hierarchy took 20 ms.

### Lens-aware selection

[Cesium's screen-space error criterion](https://cesium.com/learn/cesium-native/ref-doc/selection-algorithm-details.html)
motivates using projected size for refinement. Here the quantity is the
horizontal sampling interval. A render target of height H and vertical
field θ requests K = H / (8 tan(θ/2)), bounded below by the scene's
existing pitch and above by 2048. Each of the main view, water reflection
and rear mirror uses its own projection. If a grazing view exhausts its
buffer, selection restarts with a smaller K for the whole view. Shorelines
and house foundations receive the actual K so their facet queries agree.

Run `build/inspection PREFIX 28 1280 relief` with the forest lab makefile.
At 2 km from a western cliff in Olden the old 168 setting submitted 9
patches through a 10° vertical field and one through 2°. The same views
now submit 132 and 13, with 2.5 m intervals at the target. On a 780M the
median terrain depth pass was 0.149 and 0.059 ms respectively. Counts
include terrain behind the visible wall. Finer sampling alone does little
for streaking in the rock material or missing surveyed detail.

## 14 · Does rasterization keep the seams closed?

One depth-only draw uses [reversed floating-point depth](https://docs.vulkan.org/guide/latest/depth.html).
No per-pixel position or normal targets. `tests/relief.cpp` replaces
terrain with an analytic incline and compares ray-plane intersections in
eight rotated views. On each GPU, 2,350,110 expected samples covered,
zero holes. Peak relative view-depth error under 0.089%. This checks
coverage on a plane, including patch boundaries, rather than accuracy
on curved terrain.

## 15 · Can a distant ridge cast a soft shadow without a per-frame trace?

[Line-sweep terrain lighting](https://rreusser.github.io/notebooks/line-sweep-terrain-lighting/)
and [height-field shadows](https://elib.dlr.de/101497/) suggest a world-space
scan. Align with the dominant sun axis and shear along the other.
For each step i an occluder j blocks heights up to
`max(h[j]+j·rise, j<i)−i·rise`. Our scan carries **two** maxima, one per
solar limb. Each workgroup handles a ray in blocks of 256 cells, resetting
the numerical origin between blocks. Store both absolute and ground-relative
occlusion heights for airborne and surface queries. Sampling this texture
takes one lookup. Recompute only on changes in lighting. A smooth transition
between the two edges approximates the disc and uses a small bias.

`tests/shadow.cpp` uses non-square ridges and nine directions including
axis swaps and reversed traversal. Against a serial recurrence the largest
difference in 2,336,078 height pairs was 0.289 m on the RTX and 0.263 m
on the Radeon. Includes half-float storage and texture filtering. This is
a grid model. Occluders between samples and partial coverage of a solar
disc by several silhouettes are approximations.

## 16 · What does one frame actually cost?

[Khronos timestamp queries](https://docs.vulkan.org/samples/latest/samples/api/timestamp_queries/README.html).
Two independent recording slots, fences, queries and uniform offsets. Read
back timestamps only at slot reuse, after its fence signals. GPU durations
are differences of queue timestamps masked to valid bits. Pass timings
include overlap and ordering effects. `build/cost 1920 2600 400 1` replays
a moving camera without presentation, PNG readback or simulation. The last
flag enables timestamps. CPU work excludes fence waits. Wall time includes
the final drain. Each GPU row uses one sample per measured frame. The
benchmark groups marks by label, sums repeated passes such as `forest`
within each frame and counts skipped passes as zero. A missing frame
report invalidates a timed run. Run with `taskset -c 14,15` on this machine.

Historical checkpoint before detailed materials, 1920×1080 with a fixed sun,
K=168 on RTX 4060 Laptop. GPU median 0.238 ms, p99 1.476 ms. The initial
shadow build was 1.410 ms. Wall mean 0.3188 ms with queries, 0.2762 ms
without on a separate run. Background activity and clock scaling affect
especially the tails. These figures do not predict the finished game.

## 17 · How much sky can the ground see?

[Horizon occlusion](https://karim.naaji.fr/lsao.html) motivates the visibility
term. For each of 12 azimuths, estimate the horizon slope m from 11 geometric
radii. Restrict it to above the sea-level and tangent horizons. For surface
normal n, horizontal azimuth u, a = n.xy·u and b = n.z, integrate the
positive cosine over elevation with the solid-angle Jacobian. The per-azimuth
contribution averaged over all azimuths is
`a (π/2 − atan m − m/(1+m²)) + b/(1+m²)`. This handles slopes explicitly.
Precompute the result, local relief and an equal-area encoding of n in one
four-byte texture. `tests/skyview.cpp` checks flat ground and three bowls.
Visible fraction 1.000 on the plain, 0.510 in the finite 45° bowl, compared
with the infinite cone's 0.500 limit on both GPUs. Uniform sky approximation
for diffuse visibility. The sun uses its own visibility field.

## 18 · Can one rock scan cover a whole mountain?

[Heitz and Neyret's texture synthesis](https://eheitzresearch.wordpress.com/722-2/)
and [2026 local statistics exchange](https://diglib.eg.org/items/0538dd90-5d4c-41a0-96bc-770e63d625c6)
offer progressively richer distribution matching. We only target a rough
second-moment match. Store two normal components, square-root relative
reflectance and displacement in one field from [a CC0 scan](../../assets/SOURCES.md).
Build mips from mean linear reflectance. Use a triangular lattice on each of
three projection planes to mix three phase-shifted samples about a fixed
per-channel mean with L2-normalized weights. Project the perturbation into
the surface tangent plane. A secondary, finer scale fades with pixel size.

In `tests/stone.cpp` one-period correlation in mip 2 changed from 1.000 to
−0.006 for brightness and 0.004 for the green normal component. Standard
deviations changed from 17.64 to 17.23 and 20.39 to 19.79 code levels.
The same camera path measured a 0.407 ms median GPU time at 1080p after
these first surface changes. This test detects periodicity at one specific
distance. It cannot certify all forms of visual repetition.

## 19 · Where does snow stay?

[Cordonnier et al.](https://onlinelibrary.wiley.com/doi/10.1111/cgf.13379)
treat transport, accumulation and avalanches. Here a static seasonal
approximation combines altitude, wind shelter, aspect, local concavity,
rock displacement and slope retention. Pixel footprint widens the mask
transition. The [high pass](../../work/frames/03-high-pass.png) shows
exposed steep faces and white uplands. There is no evolving snow mass
or avalanche simulation. Terrain adapted from [©Kartverket](../../assets/SOURCES.md).

## 20 · Do land, sea and sky share one horizon?

Project the local chart around the eye with a rationalized spherical
drop `r²/(R+sqrt(R²−r²))` in metres. Apply it in the terrain vertex pass,
invert it after depth reconstruction, and intersect water analytically
against the same 6,371 km sphere used in the atmosphere. Extend culling
boxes by the maximum drop. The updated inclined-surface test intersects
an analytic curved incline. Both GPUs covered all 2,349,024 expected
samples with peak relative depth error 0.116%. Physics uses a planar
chart. This local approximation does not model global geodesics.

## 21 · How should distant slopes fade?

Following [Hillaire, §5.4](https://sebh.github.io/publications/egsr2020.pdf),
integrate a 3-D view volume of front-to-back light and transmittance.
Here a ray owns all 48 samples to 64 km with quadratic distances. The
96×54 rays also evaluate the solar shadow envelope at each sample and a
low coastal aerosol layer. Relative to the earlier one-colour distance fog,
mountain shadows now affect the air itself. The volume build measured
0.0584 ms median in a 1,400-frame 1080p RTX run. Sparse shadow samples can
still miss thin shafts, and the distant horizon blends to the global sky.

## 22 · What does the fjord reflect?

A [planar view](https://dev.epicgames.com/documentation/unreal-engine/planar-reflections-in-unreal-engine)
can see terrain outside the main screen. Reflect the eye and orientation
in sea level. Also flip the up basis to keep triangle winding consistent.
Use 12% overscan, half-resolution depth, clipped geometry and a cheaper
material. The planar assumption becomes less accurate far from the eye.

`tests/lens.cpp` checks both handedness and ray agreement after reversing
the vertical screen coordinate, including rolls and vertical flight.
At low altitude, an undersampled clipped shore leaked through to much
more distant geometry. Test nearby depths toward the shore and only extend
a much nearer low surface. At 59 m, in rows 254–304 of a 1024×576 still
view, pixels with red more than 38 levels above the vertical neighbour
mean dropped from 296 to 6. This is a local artifact diagnostic. The
[result](../../work/frames/03-still-water.png) uses [©Kartverket terrain](../../assets/SOURCES.md).

## 23 · How do wave bands share energy?

Use a [fetch-limited JONSWAP density](https://ffpack.readthedocs.io/en/latest/moduleCookbook/lsmWaveSpectra.html),
converted from angular frequency to radial wavenumber with the deep-water
Jacobian. Distribute 94% in the forward cosine-squared lobe and the rest
isotropically. Short-wave rolloff, capillary dispersion and level of
shelter are artistic controls. Four rotated 128² grids span 216, 36, 6
and 1 m. Replace hard radial cutoffs with complementary smooth weights
over bins 43–61. Each grid's random coefficients are rescaled to match
its integrated discrete height variance. A 240 s time loop quantizes
frequency, limiting phase precision loss during long sessions.

`tests/spectrum.cpp` compares the summed variance and slope power against
100,000 radial quadrature points at 3.5, 4.8 and 7 m/s wind, 18 km fetch.
At 4.8 m/s hard cutoffs gave −0.195% height energy error and −0.547%
slope error. Complementary weighting gave +0.0005% and +0.0036%.
Predicted significant wave height 0.429 m in this model. This checks
discretization against the chosen spectrum, not weather observations.

## 24 · Can two complex transforms carry four physical fields?

[WaveWorks](https://developer.nvidia.com/waveworks) uses spectral wave
models. [VkFFT](https://github.com/DTolm/VkFFT) identifies the importance
of fitting small transforms in local memory. This dedicated inverse transform
fits one row in 2 KiB shared memory. One invocation handles two inputs,
so it can do bit reversal and the first butterfly before synchronizing.
Use Hermitian symmetry to combine height and east slope in one complex
transform, north slope and vertical velocity in the other, in the local
rotated grid basis. `tests/waves.cpp` compares both GPU implementations
against explicit travelling-wave sums at 160 points across all bands
and five times. Peak differences on either GPU under 3.7 µm height,
0.000026 slope and 0.000018 m/s vertical speed.

## 25 · Where do waves go when they become smaller than pixels?

[Bruneton, Neyret and Holzschuch](https://onlinelibrary.wiley.com/doi/10.1111/j.1467-8659.2009.01618.x)
describe the transition from resolved geometry to a reflectance distribution.
Generate five filter scales across all four grids in one dispatch. Store
mean slope and mean squared slope. Subtract the squared mean to estimate
unresolved variance. Clamp small negative differences from half precision.
`tests/filter.cpp` found less than 0.007% drift in aggregate slope energy
on both GPUs across all levels. Only 0.42% remained in resolved slopes
at the coarsest level for the test instant. The sunlight lobe uses
[Smith masking](https://jcgt.org/published/0003/02/03/) with a Beckmann
distribution and a small width floor. Isotropic variance is an approximation.

## 26 · How sharp should the reflection be?

Carry unresolved angular variance from [the wave model](https://onlinelibrary.wiley.com/doi/10.1111/j.1467-8659.2009.01618.x)
into the reflection lookup. The mirror pass keeps the first four levels
in the same workgroup so there is no separate pyramid dispatch.
Broaden the sample with increasing slope spread and reduce it for nearby
objects. The luma difference from the mean of two vertical neighbors on
rows 314–447 of a 1024 × 576 view fell from 11.54 to 7.76 byte values at
59 m above sea level and from 9.24 to 7.60 at 4 m. This checks spatial
high-frequency energy. It doesn't establish temporal stability.

## 27 · How close can the viewer get to the surface?

[View-dependent ocean tessellation](https://onlinelibrary.wiley.com/doi/10.1155/2014/979418)
motivated putting vertices where the projected error is highest.
Below 128 m, draw a 512 × 192 radial mesh to a separate depth image.
Quadratic radius concentrates it nearby. Match the displacement filter
to the spacing, use three of the four bands for geometry and fade out to
the analytic horizon between 175 and 310 m. Reduce the phase of each
rotated wave grid in doubles before narrowing to floats. There is no
bathymetry-driven breaking surf or underwater mode.


## 28 · How does the nose go through vertical?

Use [Solà's body-rate quaternion convention, §4.6](https://arxiv.org/abs/1711.02508).
For linearly varying rates add the leading commutator to the rotation vector
before exponentiating. The vector is the trapezoid plus
`cross(first,last) dt²/12`. Reversing the product would suit a different
coordinate convention. Avoid trigonometric calls for turns below 0.1 rad
using local polynomials. Interpolation follows the shorter arc.
In `tests/rotation.cpp`, the single-step error relative to 4096 substeps
dropped from 5.21e-7 to 1.27e-11 rad on the changing-rate case. Separately,
1,800 vertical loops at 240 Hz left 2.08e-16 rad of drift.


## 29 · Which instant is the player seeing?

[Fixed-step simulation](https://gafferongames.com/post/fix_your_timestep/)
and [interpolation latency](https://docs.godotengine.org/en/4.5/tutorials/physics/interpolation/physics_interpolation_introduction.html)
suggest separating the committed simulation tick and the displayed
fraction. Integer nanoseconds times 240 and a quarter-speed scale give a
rational accumulator. Limit catch-up to 100 ms of real time and count
dropped time explicitly. A pause preserves the fraction.
`tests/timeline.cpp` used 30 through 1,650 display frames/s on a scripted
one-minute trip. All eight final positions and orientations were bit
identical. Peak clock error was 1.42e-14 s. Input was indexed by tick.
Polling real controllers at different cadences can still sample different inputs.


## 30 · How much can the fictional wing lift?

Use the [finite-span drag equation](https://www1.grc.nasa.gov/beginners-guide-to-aeronautics/induced-drag-coefficient/)
and a [lapse-rate atmosphere](https://www.nasa.gov/aeronautics/aeronautics-stem/bga/earth-atmosphere-model-metric/).
The design point is 13.2 m span, nominal 14 m², 650 kg. The clean lift
slope is corrected for finite aspect ratio. A continuous transition from
12° to 21° joins a linear fit to a separated-flow approximation. Blending
with flat-plate lift and pressure drag keeps drag positive through reverse
flow. The inputs are game design parameters, without measured airfoil data.
`tests/wing.cpp` swept −180° to 180° in 0.01° steps. The static model gives
25.06 m/s stall speed at sea level, 1.1836 peak lift coefficient and
30.8991 best L/D, matching the analytic clean optimum to four decimals.


## 31 · Does lift remember the last turn?

Adopt the relaxation scale of [Le Fouest et al., equation 3.6](https://www.cambridge.org/core/journals/journal-of-fluid-mechanics/article/all-you-need-is-time-to-generalise-the-gomankhrabrov-dynamic-stall-model/5DAFFF508F0811B159C53499531D1BDB).
Use 4.24 chord transit times for a single separation state. Omit the
additional stall-onset delay of the full Goman–Khrabrov model. Solve
exactly for a linearly moving target over each step with an exponential
and a small-argument series. `tests/separation.cpp` uses a 1 Hz input
at 36 m/s. The same 13° gives 1.187 on the pull and 0.711 on release.
Relative to a 61,440 Hz reference, including target motion cut the 240 Hz
absolute hysteresis integral error from 0.001997 to 0.000026.


## 32 · Can lift inject free energy during a dive?

Use a [body-relative flow](https://jsbsim-team.github.io/jsbsim-reference-manual/user/concepts/frames-of-reference/)
and borrow the rotation idea from the [Boris pusher](https://jax-in-cell.readthedocs.io/en/latest/numerics/explicit.html).
Apply half a ballistic step, rotate velocity in the section plane about
the span axis, apply analytic resistance with frozen coefficients, then
the second half step. This lets lift turn the trajectory without doing
work in the airmass frame. A moving airmass can exchange energy.
For 150,000 stress cases in `tests/forces.cpp`, naive Euler lift gained
up to 6.29 m/s in one step. The rotation's worst change was 1.14e-13 m/s.
Gravity plus lift conserved specific energy to 5.82e-11 J/kg.


## 33 · Is a small control movement still small?

A [radial stick dead zone](https://www.gamedeveloper.com/business/doing-thumbstick-dead-zones-right)
and [analytic spring step](https://www.ryanjuckett.com/damped-springs/) keep
direction and timing independent. Map 10.5–97% travel with a smooth inner
knee and blended linear/cubic response. Pitch, roll and rudder have faster
actuators than power and brakes. Brake inhibits power. A digital step
reaches 33.7% in 25 ms and 90.8% in 83 ms. `tests/controls.cpp` sweeps
360 directions at 1,201 radii. Maximum direction error 3.51e-16.


## 34 · How much lift does the turn require?

Start at [the banked level-turn load](https://www.faa.gov/sites/faa.gov/files/2022-03/pilot_handbook.pdf).
Near knife-edge the reciprocal cosine diverges. Match its value and
derivative to an odd cubic below |cos(bank)| = 0.42. Neutral load stays
below 2.6 g through a full roll. At 60° it still commands exactly 2 g.
Compute powered trim with a Newton correction for the normal component
of thrust. At 76 m/s and 700 m altitude the maximum force-balance error
over the bank sweep in `tests/trim.cpp` fell from 0.0601 to 7.71e-10 m/s².
The controller allows unloaded flight at low speed and a deliberate
pull beyond the onset of separation.


## 35 · Can the aircraft roll without steering off the flight path?

Use [relative flow kinematics](https://ntrs.nasa.gov/citations/20180002374)
to express the desired rate in the frame that follows the airmass.
Rotation of that frame is `cross(direction,acceleration)/speed` plus roll
about the velocity vector. Add the controlled changes of incidence around
the span axis and slip around the lift direction. Fade heading compensation
near vertical. In `tests/rates.cpp`, directly using body axes gave a peak
0.37 rad/s error across 8,000 cases. Transported axes gave 2.7e-7 rad/s
against a finite difference. A 60° bank at 76 m/s matched 12.8053°/s.


## 36 · Does a complete circle return to the same altitude?

The full powered-trim test showed a systematic 2.31 m sink over a 30°
banked circle even with no wind. Solve for midpoint incidence within the
velocity rotation. In attached flow this is one division,
`alpha_in/(1 + dt/2 k speed_mid slope)`. Use a predictor in separated
flow. Iterate the thrust/trim pair twice. This also improves the normal
balance in §34 to 7.11e-15 m/s². Six level tests in `tests/turn.cpp`
include a 60-second inverted straight and a 60° right turn. Worst altitude
drift across the six was 3 mm. These runs used the initial light wing.


## 37 · Which level areas in the survey are water?

[Hydro-flattening](https://grass-tutorials.osgeo.org/content/tutorials/hydro_flattening/hydro_flatenning.html)
leaves a useful signal in the height grid. Find exact flat crosses and
grow connected regions within 18.75 cm of the original elevation. Limit
the result by width and area. `tests/lakes.cpp` excludes one-cell tracks,
a sloped surface and sea, and retains a slightly stepped test lake.
77 candidates on the fjord island, with 1.39 km² at the target lake
versus the [NVE](https://www.nve.no/kart/kartdata/vassdragsdata/innsjoedatabase/)
polygon's 1.47 km². Very flat fields can be false positives.

## 38 · How should the water mask meet the bank?

Scatter a 5 × 5 binomial kernel only from accepted cells. A one-count
reduction in its central weight fits full coverage in exactly one byte.
Filtering smooths the 10 m stair steps while retaining isolated islands.
At the first mountain camera before refinement the median shoreline miss
changed from 4.03 to 3.91 px, p90 from 14.49 to 14.03 and the worst case
grew from 19.5 to 22.3. See [both calibrated views](../matching/README.md).

## 39 · Can one planar reflection follow a mountain lake?

[Screen-space planar approaches](https://remi-genin.github.io/posts/screen-space-planar-reflections-in-ghost-recon-wildlands/)
trade missing information against cost. Keep one true mirror camera for
offscreen mountains. Score candidate lakes by angular area, direction
and foreshortening. Reflect the eye about the winning level, clip lower
terrain, correct fog segment length and fade the contribution smoothly
through ties. Other surfaces reflect the sky. A test at the Geiranger
camera caught a distant lake incorrectly winning when foreshortening
was omitted. Both camera selections now pass. Elevated lakes are shaded
on the survey mesh. Only sea-level surfaces receive displaced crests.

## 40 · Does a green satellite pixel mean that it is forested?

At 10 m the same vegetation index can describe uncut pasture or tree crowns.
Use the height residual between a surface and a ground survey to label
canopy. Fit a small, regularized binned tree ensemble to visible and infrared
measurements, slope and altitude in `tools/crown-fit.hpp`. Only the output
travels to the GPU. The gap between height surveys also contains buildings,
smoothing and date mismatch. We validated spatial extrapolation locally by
reserving entire 510 m blocks of a 4.096 km square.

| Estimate | Held-out canopy fraction RMS |
| --- | ---: |
| NDVI and altitude | .4076 |
| Fitted, 113,913 training cells and 25,505 held out | .2071 |

Mean absolute error was .1364, signed error −.0091. These measurements do
not establish accuracy on another island. The compact texture retains 4
bits each of vegetation index, exposed snow fraction, predicted crown
cover and relative brightness. Colours remain free to change with lighting.
See [spectral snow estimation](https://www.mdpi.com/2072-4292/12/18/2904)
and our [June/July comparison](../geology/README.md).
The paired seasonal data changed the two compressed files to 8,214,097
and 10,684,370 bytes. Neither shader layout nor the memory footprint changed.

## 41 · What are the dimensions of a tree in the photograph?

`make build/footprint` followed by `build/footprint` back-projects the
comparison patch with the calibrated camera. The Olden shadowed stand
at about 2.85 km slant range covers roughly 3.1 m per pixel at its centre.
A nominal 5 m crown spans just 1.6 pixels, but 15 m height changes the
silhouette by several pixels. Flat albedo and normal perturbation miss
that occlusion. See the [2012 forest model](https://doi.org/10.1111/j.1467-8659.2012.03016.x)
for the scale transition and [2025 aerial crown measurements](https://foto.aalto.fi/seura/julkaisut/pjf/pjf_e/2025/PJF2025_Korpela_et_al.pdf)
for the limits of elevation-based reconstruction.

## 42 · What happens to the finish when a painted surface shrinks?

Averaging a normal loses variance, with the largest visual errors at
highlights. Following [LEAN mapping](https://userpages.cs.umbc.edu/olano/papers/lean/)
we store the mean slope in RG and a reduced scalar second moment in A.
B is the square root of the relative reflectance. For slope vector s
and nominal GGX width a, the fourth channel stores the average of
a² + dot(s,s). We subtract the squared mean slope only after texture
filtering. The resulting width is an approximation to the highlight
spread. It cannot represent anisotropy or the heavy tail of GGX exactly.

The [surface gradient framework](https://jcgt.org/published/0009/03/04/)
motivates one projection onto the tangent plane after blending three
object-space charts. The first reconstruction yields RMS slope .039477,
a neutral coarsest texel (128,128,128,53) and 4,443,700 compressed bytes.
The same offline packer reproduces the previous cliff texture byte for byte.
[Image-based glint lighting](https://www.cg.cs.uni-bonn.de/publications/kneiphof-2025-real)
is relevant for exposed metallic paint chips. Our current satin coating has
no discrete sparkle layer.

## 43 · Which landscape does a curved canopy reflect?

Reflect rays around the actual aircraft from two overlapping paraboloids,
including terrain beyond the display. Reconstruct the scene using the
altitude survey, the same landscape functions, measured lake mask,
spectral water column and current sun. Sky and paths are approximate.
Each 8 × 8 workgroup reduces the four mip levels in a single dispatch.
A guard around the shared equator and blending adjacent charts remove
the hard hemisphere edge. See [dual-paraboloid filtering](https://doi.org/10.1111/cgf.13850)
and [fast GGX convolution](https://josiahmanson.com/research/ggx_filtering/).
Mips give a low-cost lobe approximation. They are box-filtered.
Narrow terrain ridges can escape the bounded distance march and the
probe origin ignores parallax across the airframe.

The canopy uses an index of 1.49 as a [clear aircraft acrylic proxy](https://www.acrylite.co/files/content/acrylite.co/documents/product-information/acrylite-aviation/ACRYLITE-%20Aviation-Product-Brochure.pdf)
and 1.52 for the windscreen. The optical density of these historical parts
has not been measured. Each polarization gets a geometric series for
transmission and reflection through the sheet before the unpolarised
average. The sun is evaluated separately from the environment. Interior
occlusion of sky near the sill is still approximate. [Flight footage tests](../video/README.md)
show that spatially localized reflections are needed.

## Camera performance during flight

```sh
make -f Makefile -f research/engine/lab.mk build/flight-cameras
build/flight-cameras
build/flight-cameras 2560 480 2 7
```

The optional inputs select width (0 for both 1920 and 2560), measured
frames, mode (0 chase, 1 cockpit, 2 cockpit with glasses, 3 all) and
one-based air start. Use 16∶9 and a single loaded region. Each mode
uses a new journey, advances four seconds, warms 96 frames, then
measures 480 by default. Advance one 240 Hz tick per frame so each mode
sees the same flight path even when throughput changes.

Wall throughput includes CPU work, command recording, ordinary queue
overlap and the final drain. The GPU percentiles include only the
timestamped render interval. Report the total cost of each named
pass divided by all measured frames. A pass that runs occasionally
should carry only its average cost per frame. The test excludes
window presentation, HUD, audio, disk readback and film encoding.
