# Light reaching the Wyvern

This experiment covers daylight that the aeroplane blocks from reaching its own surfaces. The global sky, material response, scenery and camera response belong to other passes. The object-space calculation uses the actual generated airframe in local metres. No photograph, camera pose, colour correction or screen-space depth history enters the bake.

## What the engine currently measures

The original mesh stores a unit normal and a scalar in the fourth float. The scalar is usually 1. Pilot clothing and the inside of a few ducts had hand-set values. The surface shader already applies separate attenuation from panel gaps and recessed fasteners. Its indirect diffuse light blends ground and sky in the ratio given by the world vertical component of the shaded normal. An opaque body panel, coaming or helmet never changed that ratio. The direct sun is already a separate shadowed source.

Three ideas informed the approach.

* [Sloan, Kautz and Snyder, SIGGRAPH 2002](https://cseweb.ucsd.edu/~viscomp/classes/cse274/wi26/papers/p527-sloan.pdf) exploit a rotating rigid object's precomputed response to changing illumination. Here the sky model needs only four numbers, far fewer than a general glossy environment transfer matrix. [Jimenez et al., 2016](https://www.activision.com/cdn/research/PracticalRealtimeStrategiesTRfinal.pdf) distinguish the cosine-weighted indirect diffuse term from directional specular occlusion. [Roughton, SIGGRAPH 2024](https://www.advances.realtimerendering.com/s2024/index.html) examines hemispherical occlusion on normal mapped surfaces. The normal used for the fully open part of the transfer here is the live, perturbed shader normal.
* [Kavan, Bargteil and Sloan, EGSR 2011](https://users.cs.utah.edu/~ladislav/kavan11least/kavan11least.html) explain why interpolation of point samples is unreliable for vertex lighting. This matters particularly on overlapping fairings, thin tubes and control surfaces. A cheaper local projection suffices in this implementation. It does not solve their global least-squares system.
* Hierarchical disk methods can overcount overlapping blockers and show artifacts near vertices, as discussed by [Hoberock and Jia](https://developer.nvidia.com/gpugems/gpugems3/part-ii-light-and-shadows/chapter-12-high-quality-ambient-occlusion). The cockpit contains several nearly overlapping layers. The experiment instead tests visibility with actual triangles. [Kern et al., 2025](https://gpuopen.com/download/dobb_bvh.pdf) report benefits for rotated bounding boxes on elongated geometry. Their traversal performance results do not directly predict launch time on this small, one-use acceleration structure. A binary axis-aligned hierarchy with one forward escape index per node avoids per-ray stack storage. The shader requires neither Vulkan ray queries nor extra driver features. A newer [spatial-angular Gaussian precomputation, 2026](https://onlinelibrary.wiley.com/doi/10.1111/cgf.70542) handles richer lighting, but its minutes of scene optimization would not meet this procedural mesh's startup budget.

## Directional visibility

Let the receiver shading normal be `n`. Let `d` be a cosine-weighted direction in its hemisphere, `V(d)` the visibility of the environment through the airframe and `u` the local direction of world up. Measure

```
A = E[V]
D = E[V d] − E[V] E[d]
```

With a cosine-weighted lobe, the analytic mean direction is `2n/3`. Subtracting the *sampled* mean instead cancels residual directionality in perfectly exposed regions, even with few rays. The sample frame follows [Duff et al., JCGT 2017](https://jcgt.org/published/0006/01/01/) to avoid a singularity at the lower pole.

For a sky of constant radiance above the horizon, the exact open-surface sky fraction is `s = (1 + dot(n,u))/2`. Replace only the occlusion correction by its first spherical moment. The coefficient of the linear term in the Legendre expansion of the upper-hemisphere indicator is `3/2 × integral_0^1 x dx = 3/4`. The transferred sky and ground weights then become

```
S = clamp(A s + 0.75 dot(D,u), max(0,A+s−1), min(A,s))
G = A−S
```

The bounds follow from the overlap of two sets of measure A and s. They keep each contribution nonnegative and no brighter than its open-surface value. Inverting the aircraft exchanges the two weights. Setting sky and ground radiance equal leaves the exact integrated visibility A. Unlike a normalized bent normal, this representation stays well-defined even in a sealed cavity. Since `Var(d_i) ≤ 1/4` under the cosine-weighted lobe and `Var(V) ≤ 1/4`, Cauchy–Schwarz bounds the true covariance components by 1/4. The packing uses eight bits for A and 8, 8, 7 bits for the three centred components. Restricting the high byte to 2 through 126 leaves only normal, finite bit patterns in the existing float slot. No new vertex-buffer bytes or flight-time visibility textures are required. The extra interpolated scalar carries the projected correction for the current bank and pitch.

The baked transfer uses neutral control and pilot poses. Spinning blades are excluded to avoid freezing an arbitrary azimuth in the paint. The direct illumination still follows live articulated geometry. Glass is treated as an open aperture in this visibility calculation. Hand-set scalar values act as upper bounds for unresolved cavities. The dynamic surface-gap factor can then modulate the result once. This calculation models escaped indirect daylight. It does not trace colour bleeding or the radiance reflected from blocked directions. Scalar attenuation of a glossy term is an approximation, especially at grazing angles.

## Triangle fit

At the three cyclic permutations of barycentrics (2/3,1/6,1/6), the average of a linear signal equals its value at the centroid. If the measured signal at each point is q_i and their mean is m, the recovered linear corner value is `m + 2(q_i−m)`. Incident faces vote by area. This is a local finite-element projection with area averaging. A linearly varying signal shared by adjacent triangles is reproduced before quantization if the measurements are exact. A high contrast visibility discontinuity on one large face or an intersecting solid is the primary weakness to test. No face subdivision occurs in the flight renderer.

## Direct sunlight

The existing broad map spans 15.75 m at 1024 texels. One texel covers 15.38 mm. The old normal displacement can reach 22.46 mm before the depth comparison itself, larger than many of the details that cast shadows onto the cockpit. [Pettineo's shadow mapping study](https://therealmjp.github.io/posts/shadow-maps/) and [Microsoft's treatment of receiver-plane corrections](https://learn.microsoft.com/en-us/windows/desktop/DxTechArts/cascaded-shadow-maps) describe the tradeoffs between constant, normal and receiver-plane bias. [Khronos specifies the gather order](https://docs.vulkan.org/glsl/latest/chapters/builtinfunctions.html) as upper row left to right, then lower row right to left in increasing texture-coordinate notation.

Engine comparison frames use survey terrain adapted from © Kartverket under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See [asset provenance](../../assets/SOURCES.md).

## Motion and packing

Two consequences of the distinction between local shape and articulation are important here. [Sloan et al.](https://www.ppsloan.org/publications/ldprt_final05.pdf) rotate the transfer with a deforming surface. [Feng et al.](https://diglib.eg.org/server/api/core/bitstreams/a84edf4a-0174-4c09-9e5f-575351c00576/content) discuss precomputing over a sampled pose space. Ailerons, rudder and elevators rotate the three components of D with their skin. For the split brakes, a rotation would move the almost-zero value measured between the closed plates into full daylight. The transfer itself has to change.

A single hierarchy holds the rest of the aircraft and three sets of brake triangles at zero, half and full travel. The three signs of the one-based vertex numbers indicate which poses intersect each triangle. The same hinge definitions control rendering and the bake. A quaternion in push constants rotates the probe normals. The half-angle rotation comes from the normalized sum of the identity and full rotation quaternions. Only brake receivers evaluate the two additional poses.

The brake vertex identifiers occupy the integer range 15 through 18. At these magnitudes a single-precision number has at least 19 fractional bits. The upload puts a six-bit open visibility, four-bit half visibility and three signed open moment components of three bits each into that fraction. The integer part stays unchanged. The identifiers of the pilot joints already use fractional weights and are untouched. A quadratic through the three visibility values is clamped into [0,1]. Directional covariance interpolates the two endpoints. The per-fragment sky energy bounds still apply.

An area-weighted study used 600 random positions over both brake pairs, 384 hemisphere directions per pose, 12 commands and six horizon orientations. It included receivers inside other solids to expose contact issues. Results on the 111,988-vertex model were as follows.

| Travel | Frozen visibility RMS | Linear endpoint RMS | Three-pose RMS | Three-pose sky RMS |
|---:|---:|---:|---:|---:|
| 0% | .0539 | .0539 | .0539 | .0328 |
| 10% | .1491 | .1254 | .0950 | .0643 |
| 30% | .2904 | .1757 | .1001 | .0759 |
| 50% | .4072 | .1654 | .0816 | .0650 |
| 80% | .5600 | .1249 | .1056 | .0700 |
| 100% | .6350 | .1126 | .1126 | .0739 |

At full deflection, the thirteen largest errors all came from lower hinge receivers that had zero escaping rays where the moving skin entered the fixed wing. The fit deliberately omits sealed samples when neighbouring samples on the same triangle have a view outside. This keeps buried geometry from blackening exposed skins, but the estimate on the buried portion is unreliable. Indirect light on the stationary wing still uses the closed pose. Dynamic direct shadows follow all live geometry.

## Measuring the bake

The CPU oracle uses a separate double-precision median-split tree. Its intersection test intersects a plane and checks three oriented edges. Its sample set spans the full sphere with repeated cosine weighting. The GPU uses a different, cosine-distributed hemisphere and a barycentric triangle test. Four ideal GPU tests at 512 rays per probe covered fully open and fully blocked patches, a half-plane blocker and a disc. Absolute area error stayed below .002 and vector error below .0022. The hinge test additionally rotates tiny patches below a broad plane. At full travel, the analytic lower-hemisphere irradiances are .5577 and .2705 for the two hinge axes. The four packed estimates were .5556, .5714, .2698 and .2698.

A 101,786-vertex airframe revision gave 2,820 exterior-accessible probes, including 1,541 cockpit probes, out of 3,600 random triangle choices. Each reference used 768 directions per hemisphere and eight attitudes, including inverted. The table reports RMS error in the fraction of unblocked cosine-weighted irradiance originating above the horizon. The scalar estimate is the same bake with D set to zero.

| Rays per probe | Scalar RMS | Directional RMS | Directional cockpit RMS | Startup GPU ms |
|---:|---:|---:|---:|---:|
| Original hand values | .3363 | .3363 | .4254 | 0 |
| 12 | .0649 | .0480 | .0467 | 91.2 |
| 24 | .0614 | .0419 | .0377 | 163.3 |
| 48 | .0599 | .0393 | .0344 | 277.7 |

These estimates weight triangles equally and therefore emphasize detailed assemblies. They do not measure screen-space error or include the response of the display. Changes in mesh revision or sample distribution change the numbers. The 24-ray fallback on the later three-pose model used 11.786 MiB transient hierarchy storage and 9.662 MiB sample storage on the GPU. The buffers and both compute pipelines are released before flight.

## Startup and invalidation

The normal startup path reads `assets/aircraftlight.efa` if it matches the procedural mesh. The 32-byte EFA1 header records vertex count, rays per probe, transfer revision, geometry fingerprint and payload checksum. The file carries four bytes per vertex and four additional bytes per brake vertex. Header and payload are native words. Independent accumulators using the multiplication constants from [FNV](https://www.rfc-editor.org/rfc/rfc9923.html) hash the vertex attributes, topology and hinge settings. The hash is for accidental mismatches. Missing files, stale geometry, short reads, appended data, corrupt payloads, incompatible revisions or invalid part identifiers leave the source metadata intact and trigger a live GPU calculation. A cache hit needs no tracing scratch buffers or compute pipeline creation. The offline tool re-reads and verifies all encoded floats and part numbers before renaming the temporary file.

The 111,988-vertex revision with 960 brake vertices occupies 451,824 bytes at 128 rays per probe. Updating lofts, cockpit instruments, crew meshes or any other vertex source requires rebuilding the asset for a fast cache hit. The live path still works while the aircraft changes. All flight-time work uses the ordinary 48-byte vertex and existing index buffer, with one extra scalar interpolated between vertex and fragment shaders.

## Shadow filtering and precision

The receiver reconstructs the four neighbouring texel offsets analytically. A distance along the orthographic light axis times the light-normal cosine plus the dot product of the lateral offset with the same normal is the signed separation from the local receiver tangent. This form avoids division by a vanishing cosine at the terminator. A quarter-texel normal displacement scaled by the incidence sine and a smooth .16 to .32 texel comparison threshold handle curvature and raster precision. One hardware gather supplies the depth samples. The sensor-independent terrain and water receivers retain their own filtering for larger footprints.

A first variant used a derivative-derived facet normal. The discontinuity it caused across triangles on the pilot's clothes and gloves survived high sample counts. [Chiang, Li and Burley](https://disneyanimation.com/publications/taming-the-shadow-terminator/) discuss terminators with perturbed shading normals. Here the coarse triangles approximate a smooth body. Its continuous interpolated tangent before bump mapping defines the support plane for the shadow comparison. On convex cylinders of radii 9, 30, 100 and 400 mm with 8, 12 or 24 sides, across 40 light phases, the maximum shared-edge jump in the facet variant was .3670. The continuous plane reduced it to below .00005. The hardest synthetic shape, a 400 mm radius with just eight sides, still had .0163 RMS cosine error at the original 15.38 mm pitch.

A separate CPU rasterizer compared single-sample depth fields with direct visibility from 13 samples across a nominal .00465 radian solar radius, consistent with the Sun's [apparent diameter from Earth](https://science.nasa.gov/learn/basics-of-space-flight/chapter1-1/). There were 29,692 positive-cosine cases across eight sunlight directions and 16,474 of these were near the cockpit. The opaque test excludes rotating propellers. RMS below refers to visibility error times the positive smooth-normal cosine.

| Map and filter | All surfaces | Cockpit | Cockpit bias |
|---|---:|---:|---:|
| 1024² D32, previous four gathers | .1040 | .1235 | +.0117 |
| 1024² D32, continuous plane | .0916 | .1080 | +.0008 |
| 1440² D16, continuous plane | .0813 | .0962 | +.0008 |
| 1536² D16, continuous plane | .0803 | .0942 | −.0001 |
| 2048² D16, continuous plane | .0728 | .0854 | −.0013 |

[Khronos requires sampled D16 depth attachments](https://docs.vulkan.org/guide/latest/depth.html). [NVIDIA's resource guidance](https://developer.nvidia.com/blog/advanced-api-performance-memory-and-resources/) motivated testing smaller formats, and [its GPU analysis guidance](https://developer.nvidia.com/blog/the-peak-performance-analysis-method-for-optimizing-any-gpu-workload/) motivated a position-only stream. At 15.75 m of orthographic depth range the D16 step is .2403 mm. On the RTX 4060 Laptop GPU, the final pose at 1536² had 210,656 covered texels, zero coverage differences from D32, .0699 mm RMS depth difference and .1347 mm maximum. The position-only stream cost 1.72 MiB at 112,987 vertices and failed to improve median time, so production keeps the shared vertex stream.

The isolated shadow pass interleaved all variants in randomized order over 97 light and aircraft poses after 24 warm-up rounds. These timings include transitions and 163,336 triangles per draw.

| Format and side | Actual allocated MiB | GPU p50 ms | GPU p95 ms |
|---|---:|---:|---:|
| D32 1024 | 4.00 | .0430 | .0481 |
| D16 1024 | 2.00 | .0430 | .0461 |
| D16 1440 | 4.22 | .0502 | .0532 |
| D32 1536 | 9.00 | .0532 | .0614 |
| D16 1536 | 4.50 | .0512 | .0563 |
| D32 2048 | 16.00 | .0717 | .0809 |
| D16 2048 | 8.00 | .0645 | .0737 |

The selected 1536² D16 map resolves 10.25 mm per texel and adds .50 MiB. A second paired test used the complete renderer with moving rotors, the new transfer, the same exposure and deterministic, non-temporal cameras at 1920 × 1080. Two aircraft instances share the rest of the renderer. Each has a separate frame slot and matching landscape shadow descriptor. Each of the 47 post-warmup pairs renders the same scene twice in randomized order. Times below include the aircraft shadow and all aircraft colour work. The figures predate the separate mirror work. Changing terrain timing prevents attributing full-frame p95 variation to the shadow map alone.

| Camera | D32 1024 p50 / p95 ms | D16 1536 p50 / p95 ms |
|---|---:|---:|
| Instruments | .8062 / .8401 | .8102 / .8428 |
| Forward cockpit | .4903 / .4995 | .4978 / .5109 |
| Port | .4657 / .4752 | .4753 / .4850 |
| Tail | .2969 / .3010 | .3045 / .3091 |

## Shadow edges under magnification

The 1536² whole-aircraft projection resolves 10.25 mm per texel. At rail level several output pixels can fall between adjacent shadow texels. The four samples of a single bilinear comparison can reproduce a staircase. In close cockpit views several separate parts of an instrument can occupy one texel. A larger filter alone cannot recover their geometry.

The direct-light pass uses two complementary measures.

* The absolute determinant of the projected screen-to-shadow differential estimates shadow texels per output pixel. As the pixel area drops below .75 texel², the receiver moves from one gather toward a continuous six-by-six footprint. Each sample is compared against the local tangent before filtering. The separable weights interpolate the five coefficients `[1 2 2 2 1]` across each axis. A soft contrast curve restores edge width while preserving 50% coverage. Near-contact height and disagreement between the two coverage estimates keep small blockers on the original filter. Blades and wires already have analytic subpixel coverage and use the derivative-free receiver. The [SIGGRAPH 2025 HypeHype lighting notes](https://www.advances.realtimerendering.com/s2025/content/s2025_stb_lighting_v1.1_notes.pdf#page=38) provide a useful single-gather comparison.
* A second 2048² D16 projection covers 2.25 m across the cockpit. This gives 1.10 mm per texel for 8 MiB of extra storage. [Zhang et al.](https://developer.nvidia.com/gpugems/gpugems3/part-ii-light-and-shadows/chapter-10-parallel-split-shadow-maps-programmable-gpus) explain how multiple projections improve sample allocation. The cockpit is rigidly located on this aircraft, so the smaller window follows the airframe in light-space XY. Its depth range stays at 15.75 m. Turning the camera or zooming never moves the grid. A transition band interpolates visibility near the window boundary. The additional pass runs only for a visible aircraft with an internal camera. It casts the entire opaque aircraft and the rotating blades with the same shutter interval. As in [Fernando's percentage-closer soft shadows](https://developer.download.nvidia.com/shaderlibrary/docs/shadow_PCSS.pdf), the estimated blocker distance controls the penumbra. Here the clipped height moment protects contacts and the full moment estimates the solar disc radius. The penumbra is bounded by the six-texel support. Widely separated layers can have different true penumbrae, so the single mean is an approximation.

### Port rail measurement

The native 260 × 84 inspection frame uses clear sky, a fixed exposure and one frame without temporal accumulation. The test linearly interpolates the 20%, 50% and 80% green-channel crossings between directly lit paint and its shadow across 109 columns. Jitter is the RMS difference of the midpoint from its 25-column moving average, excluding incomplete windows. The image measurement is confined to the lab.

| Sun bearing relative to heading, elevation | Single gather jitter in px | Reconstructed jitter in px | Original / new 20–80% width in px |
|---|---:|---:|---:|
| −22°, 31° | .326 | .106 | 1.063 / 1.023 |
| −25°, 38° | .340 | .143 | 1.088 / 1.068 |
| −72°, 52° | .297 | .086 | 1.062 / 1.092 |
| −114°, 48° | .307 | .095 | 1.094 / 1.143 |

Average midpoint movement was below .020 px in each case. The baseline uses the release shaders before the wider comparison filter. The reconstructed column uses the later integrated renderer, including changes to unrelated passes.

### Cockpit visibility reference

The independent CPU test casts 2,048 primary rays per view, keeps opaque surfaces within 3 m, and evaluates eight sun directions. It omits the pilot and rotating blades and uses neutral static geometry. At each positive-cosine site it traces 19 directions across the solar disc. The following RMS errors measure visibility error multiplied by the positive normal cosine. The scalar CPU reconstruction uses D16 rounding and a tangent-plane approximation of a 1080p pixel footprint. The 1536 and 2048 columns for the smaller window use solar-angle adjustment unless specified.

| View | Positive sites | Whole aircraft | 1536² cockpit | 2048² fixed width | 2048² solar |
|---|---:|---:|---:|---:|---:|
| Forward 65° | 4,230 | .12659 | .04733 | .04701 | .04621 |
| Instruments 32° | 11,963 | .13039 | .05163 | .04561 | .04329 |
| Airspeed 10° | 14,655 | .15159 | .05411 | .04577 | .04386 |
| Airspeed 4° | 15,809 | .16206 | .06093 | .05909 | .05378 |
| Starboard 42° | 9,435 | .12714 | .04854 | .04569 | .04385 |

At 4° zoom, 1,334 whole-map samples were too dark by over .25 in these units and 179 too bright. The smaller projection with solar-angle adjustment reduced those counts to 134 and 60. Remaining errors include submillimetre edges, compound blockers and the difference between interpolated and geometric normals.

### Paired GPU test

The 1920 × 1080 Vulkan test renders each pair in randomized order on an RTX 4060 Laptop GPU. Both paths use the same wide-map filter, the normal shutter model and actual aircraft geometry. One frame slot omits the extra draw and uses a one-texel placeholder. Ten warm-up pairs precede the 41 measured pairs per view. Times include shadow casting and all aircraft drawing. Desktop contention affects the tails. The exterior control images were byte-identical.

| View | Whole aircraft p50 / p95 ms | With cockpit projection p50 / p95 ms |
|---|---:|---:|
| Forward 65° | .9392 / 2.1216 | 1.1750 / 1.1822 |
| Instruments 32° | 1.1117 / 2.3258 | 1.3243 / 1.3360 |
| Airspeed 10° | .9581 / .9748 | 1.1809 / 1.1970 |
| Airspeed 4° | .9773 / 1.0012 | 1.1649 / 1.1932 |
| Facing the rotor | .7488 / .7583 | .9250 / 1.9680 |
| Exterior port | .6318 / .6423 | .6331 / .6403 |

To reproduce the captures and reference from the repository root, use a private build directory and the normal build dependencies.

```sh
mkdir -p .cache/aircraftlight
make BUILD=build-aircraftlight -f Makefile -f research/aircraftlight/lab.mk \
    build-aircraftlight/aircraftlight-edge build-aircraftlight/aircraftlight-cabin \
    build-aircraftlight/aircraftlight-cabin-accuracy
tools/validate build-aircraftlight/aircraftlight-edge .cache/aircraftlight/rail- 1
tools/validate build-aircraftlight/aircraftlight-cabin .cache/aircraftlight/check- 1 1248
build-aircraftlight/aircraftlight-cabin .cache/aircraftlight/camera- 41 1920
build-aircraftlight/aircraftlight-cabin-accuracy 2048 2048
build-aircraftlight/aircraftlight-cabin-accuracy 2048 1536
```

### Bake scheduling

A single 128-ray dispatch of the whole cockpit tripped the Radeon 780M graphics queue timeout. [The DRM scheduler tracks timeouts at job granularity](https://www.kernel.org/doc/html/latest/gpu/drm-mm.html), so each range gets a separate submission and fence. Subdividing a single command buffer would leave the scheduler with one long job. Neither system timeouts nor sampling density change.

The work limit is 6,291,456 primary visibility rays per submission, in groups of 64 faces. The longest test configuration of 1024 rays per probe therefore submits at most 2048 faces per job. Each face keeps its original index and angular sequence. Only the last job projects all probes onto the mesh. The live fallback uses the same path. Cached launches bypass these jobs entirely.

On the flight-computer mesh at 128 rays, the Radeon completed the bake in 3.29 s of summed GPU time. Using 32 times smaller batches took 32.5 s with the same bytes. On the RTX 4060 Laptop the bounded bake took 1.27 s versus 0.86 s in one dispatch, also with identical output. These times are for rebuilding the asset, separate from frame performance.
