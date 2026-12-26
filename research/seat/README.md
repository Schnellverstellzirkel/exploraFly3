# Wyvern S.4 seat

## Identification and the visible assembly

The chosen configuration is the automatic Martin-Baker Mk. 2B after Wyvern modification 174. The S.4 also flew with the Mk. 1B. The particulars below describe a visual model for a free-flight game. There is no operating or firing simulation.

* [Air Ministry A.P. 4272C-P.N., January 1955, part I](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p1.pdf#page=11) shows the Wyvern Mk. 2B, its equipment, the inboard edge of the starboard controls and the footrests removed by modification 174. The double-ended keyhole in the guard is clear in the [control lock detail on p. 19](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p1.pdf#page=7).
* [A.P. 4288N, Vol. 1 §6, ch. 1](https://scottbouch.com/rtfm/uk/sequential/ap/4288/n/v1/s6/ap4288n-v1-s6-c1.pdf) covers the Wyvern Mk. 2B specifically. Paragraph 3 identifies a large horizontal red handle. Figures 1 and 2 show the overall appearance with and without a crew member. The unmodified seat has footrests. [Ch. 3, figs. 1, 2, 5, 6, 7](https://scottbouch.com/rtfm/uk/sequential/ap/4288/n/v1/s6/ap4288n-v1-s6-c3.pdf) show paired moving beams, one hollow perforated guide, bucket pressing, radius arms, leather pad, four overlapping top flaps, port pipework and the starboard time-release unit. [Ch. 6, fig. 1](https://scottbouch.com/rtfm/uk/sequential/ap/4288/n/v1/s6/ap4288n-v1-s6-c6.pdf#page=2) shows the cloth pack shape and webbing.
* [A.P. 129, Vol. 1, Part 1 §5 ch. 5, tables 1 and 2](https://scottbouch.com/rtfm/volume/ap/129/v1/ap129-v1-p1-s5-c5.pdf#page=3) and A.P. 4288N agree with the Mk. 2B plate on p. 26 of the Pilot's Notes about a ZF harness, despite the adjacent text on p. 25 using ZD. The pilot module owns webbing. The back is a Mk. 8A parachute and a pad. The seat cushion represents the K dinghy pack, Type J, and the front pocket over the emergency oxygen supply.
* [Martin-Baker's Mk. 2 family page](https://martin-baker.com/ejection-seats/mk2/) confirms the Wyvern installation and back and pan pack layout. Its general photograph shows striped controls and lower furniture differing from the 2B in the above documents. Aircraft-specific photographs and the explicit colour in A.P. 4288N take priority.

Only original geometric approximations are emitted. No scan or photograph is loaded by the application. Dimensions and material hues unavailable in drawings are estimates constrained by cockpit, pilot and helmet clearances. The marking text is limited to wording legible in the original views.

## Geometry and fit

`fly::wyvern::seatInterior(Builder &)` in `engine/seat.cpp` appends one static component of the opaque cockpit. The seat uses metres, positive x to starboard, positive y forward and positive z up. The cushion centre is at (0, −0.183, 0.730). The parachute contact plane recedes 0.17 m per metre of height. The forward face of the head pad is at y = −0.392. The shoulder rollers meet the inner and outer webbing at |x| = 0.108 and 0.145, y = −0.439 and z = 1.328. The lap swivel crosses |x| = 0.193, y = −0.225 and z = 0.818. Pilot motion, clothing, straps and intercom cable belong to `aviator.cpp`.

The folded lid, port tube, starboard casting, clamped lifting line, diagonal guard and red handle have different silhouettes. The guide and control-lock perforations are actual openings with cut edges. The control-lock pressing joins two sampled loops around each opening, so the mesh can cast the silhouette with the ordinary depth pass. Each pad uses a loaded contact surface, a rolled edge and a blind side against its support. A nearly parabolic central normal field eliminates the diagonal highlights seen on the first flat fan. The front ties cross the radius of the pack before disappearing under the pan. One continuous band follows both corners of the parachute container.

The first straight guard intersected the trousers near the forward lip. Rolling each complete pressing outward 0.028 rad about its lower fold preserves rivet, slot and hinge alignment while opening the upper mouth. The adjusted port panel then met the elevator trim wheel. The cockpit frame now seats that wheel deeper in its pocket. This was checked on both assemblies together and across the pilot control range.

### Registration against period photography

`research/seat/fit.py` projects manually identified landmarks on two scans from A.P. 4288N. Each view has its own heading, elevation, bank, two image offsets, apparent scale and inverse distance. It uses [SciPy bounded least squares](https://docs.scipy.org/doc/scipy/reference/generated/scipy.optimize.least_squares.html) with the smooth L1 loss at 12 px. The geometric model stays fixed during each solve, including the pan height. The script also refits after excluding each corresponding pair and reports the prediction error of that pair. The coordinates refer to the unmodified page, x right and y down from the top left.

| Plate | Page pixels | Pairs | Median px | RMS px | Held-out median px | Held-out RMS px |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| [Ch. 6 fig. 1, front](https://scottbouch.com/rtfm/uk/sequential/ap/4288/n/v1/s6/ap4288n-v1-s6-c6.pdf#page=2) | 1016 × 1440 | 14 | 15.61 | 18.63 | 19.68 | 25.73 |
| [Ch. 3 fig. 7, starboard unit](https://scottbouch.com/rtfm/uk/sequential/ap/4288/n/v1/s6/ap4288n-v1-s6-c3.pdf#page=6) | 931 × 1320 | 18 | 18.22 | 24.27 | 25.74 | 31.61 |

Both fits approach the weak-perspective limit of the chosen range. The derived poses are inspection aids. The front test covers approximately 621 px of the seat. The largest front discrepancy is the top of the pack, about 35 px. The witness is unloaded, carries the older footrests, and has an unknown setting within 4 inches of pan travel. The largest side discrepancy is the upper shackle at about 58 px. Raising it by the corresponding projected amount would exceed the available hood space. The scanned marks have ambiguous depth, particularly the shackle and the handle. The helmet, cockpit and glazing constrain the physical installation. The measurements are sparse registration errors on drawings and scans used to refine the model. They do not establish exact dimensions, colour agreement or a dense image match.

## Detail at pilot eye distance

The offset eyewear mount can rotate to within a few centimetres of the pad. The original metal finish was projected over that entire area. [A.P. 4288N §6 ch. 3, paragraph 8 and fig. 6](https://scottbouch.com/rtfm/uk/sequential/ap/4288/n/v1/s6/ap4288n-v1-s6-c3.pdf) identifies leather, the two pins and lined canvas. A [Mk. 2FKR museum detail](https://ejectionsite.com/mba/mk2-5.jpg) gives a secondary reference for sewn edges and folded cloth on a different variant. The cut of the gusset, cover colour, seam spacing and wear are inferred. None of the photographs are texture sources.

The front of the pad now uses orthogonal sections with a depressed centre, a raised cheek at either side, a narrow compressed channel 62 mm from the centreline and gathers at the rolled margins. A continuous side panel wraps the perimeter. The shader receives lengths in metres along the two section curves and around the welt. It places slightly staggered stitching at 3.8 mm pitch with a compressed channel and needle holes. Pressings have a separate coordinate for wear at their exposed edges. The folded face screen, keeper with an open eye, collars, sleeves and pin retainers have their own geometry.

[Leather structure](https://diglib.eg.org/server/api/core/bitstreams/e1d8915e-79fa-4d7a-9a83-19d91bd0e4a4/content) and [procedural cracks](https://cg.cs.uni-bonn.de/backend/v1/files/publications/mueller-2007-procedural.pdf) inform the irregular cell crowns and furrows. Two scales of distorted sampling give short grain and long wrinkles. The renderer uses [surface gradients](https://jcgt.org/published/0009/03/04/) for curved geometry. Warping uses the unwarped footprint as an approximation. Following [LEAN mapping](https://userpages.cs.umbc.edu/olano/papers/lean/), the mip chain stores mean slopes. One scalar second moment estimates the unresolved energy added to the fourth power of the perceptual roughness. This approximation neglects the anisotropy of the residual. The remaining channel is a tint multiplier. The texture and mips are generated once at startup.

[Multiscale cloth research](https://doi.org/10.1145/3641519.3657426) and [hybrid fabric optics](https://research.nvidia.com/labs/rtr/publication/yu2025realistic/) motivate separating yarn-scale structure and fibre response. Canvas here uses a low-cost woven pattern with each direction filtered independently by the pixel footprint. The shared cockpit fabric lobe supplies fibre sheen. There is no per-fibre tracing or measured material fit.

### Relief costs

An earlier 5,885-vertex, 7,152-triangle revision compared direct cellular evaluation with a 512² prefiltered texture. Both used the same mesh, crew, 1536² shadow and 1280 × 960 output on the RTX 4060 Laptop GPU. These are isolated seat medians in microseconds, computed as below, before the focused shadow pass.

| View | Direct | Prefiltered |
| --- | ---: | ---: |
| Eye aft | 145.95 | 108.93 |
| Eyewear aft | 363.74 | 270.78 |
| Eyewear at −150° | 450.05 | 296.86 |
| Eyewear above grip | 222.43 | 189.76 |

At fixed 42 µm texel spacing, reducing the texture from 512² to 256² lowered the nine-level final RGBA8 allocation to 349,524 bytes from 1,398,100 bytes for ten levels. In 21 runs on one logical CPU, generation p50 / p95 fell from 12.34 / 12.77 ms to 2.95 / 3.15 ms. The smaller map repeats every 10.752 mm. `tests/seat-fabric.cpp` checks slope and tint at every level and compares samples displaced by one period. The raw slope field repeats exactly. After the chart distortion the normalized dot product was −0.0036 horizontally and 0.0048 vertically. This checks the first period, leaving longer-range and perceptual repetition unquantified. RMS slope was 0.1111. The mean square slope changed from 0.01235 to 0.01250 across all mips. Three of the 65,536 base texels hit a slope or moment limit.

## Checks and performance method

* `tests/seat.cpp` checks material boundaries, finite unit normals, winding, index validity, state restoration, budget, the metric charts, head pad compression, keeper aperture, actual openings on both guards and the floor and console limits. For the hood it reports both a vertex comparison against the continuous loft and a measurement against the triangles returned by `Builder::glazing`. [Successive half-plane clipping](https://www.cs.helsinki.fi/group/goa/viewing/leikkaus/intro2.html) retains the seat height on the projected overlap of each pair. The difference in height between the two planes is affine over that overlap. Evaluating it at all resulting corners includes the edges between original vertices.
* The helmet check bounds the support of every hard-cap vertex through arbitrary yaw and tilt up to ±0.153 rad about (0, −0.25, 1.425). Cauchy–Schwarz bounds the rotated horizontal components. Each seat triangle must separate from the resulting envelope along one of 91 axes or vertically below it. The resulting gap is a conservative lower bound for the hard cap. The test does not model soft garment pressure.
* `tests/seat-fit.cpp` checks the hard seat against the tub, canopy frame and neutral controls with explicit contacts for the floor and rear mounts. It then uses `pilot-check.comp` to skin the moving limbs at 25 poses, covering a 5 × 5 pitch and roll grid, pedal commands from −1 to +1 and five lever settings. Longitudinal bins and bounding boxes narrow the pairs before triangle edge crossings are tested. This test detects strict surface crossings in sampled poses. It omits coplanar contact, cloth, the harness attachments and intermediate poses.
* The implementation follows [GPUOpen's discussion of indexed vertex reuse](https://gpuopen.com/learn/mesh_shaders/mesh_shaders-from_vertex_shader_to_mesh_shader/), [meshoptimizer's locality guidance](https://meshoptimizer.org/) and [NVIDIA's Vulkan performance recommendations](https://developer.nvidia.com/blog/vulkan-dos-donts/). Adjacent rings emit their indices locally. Small tapered shafts without a wrapping chart share the seam. Each spoke uses the unit radial vector plus the shaft vector scaled by the radius difference divided by the squared shaft length, normalized once at both ends. This avoids finite differences on straight tapers. Slotted heads and glyphs reuse the cockpit helpers and atlas. There are no additional game draw calls, shader passes, image assets, per-frame seat updates or per-frame CPU transfers.
* `research/seat/bench.cpp` uses production Vulkan vertex processing, seat and pilot fragments, startup visibility bake, 1536² D16 shadow map and 2048² D16 focused cockpit shadow for seated views, HDR target, hide, enamel, instrument and letter atlases and print pass. Inspection uses a neutral backdrop and reflection field, clear weather, a sun at 57° azimuth and 42° elevation, and 950 m origin height. The isolated test excludes the hull, glass, rest of the cockpit, world and temporal processing. Empty and occupied meshes are baked separately. Eye views retain the crew and omit the external head geometry in both draw and cast.
* The timing method follows [Khronos timestamp queries](https://docs.vulkan.org/samples/latest/samples/api/timestamp_queries/README.html) and the [Vulkan profiling guide](https://docs.vulkan.org/guide/latest/profiling.html). After 40 warm-up pairs the bench alternates 161 full and 161 control submissions. The control omits the seat indices in both cast and colour while retaining depth clears, bindings and any pilot. The geometry and visibility bake remain resident. Asset transfer, bake, sky, print, CPU fences and PNG output are outside the measured interval. Stage splits are approximate because the GPU can overlap work. Differences of medians are reported for paired configurations. Timings are local to the test hardware, configuration and shader revision.

## Results and reproduction

On the target Ryzen 7 7840HS, the complete mesh has 7,082 vertices and 8,692 triangles. At 48 bytes per vertex and four bytes per index, it contributes 339,936 bytes of vertices and 104,304 bytes of indices, totalling 444,240 bytes in the aircraft upload. These are payload sizes. Driver allocation granularity, visibility-bake scratch, vector capacity and GPU cache traffic are outside that count. At startup the production visibility baker uses 64 bytes of temporary probe data per face on a cache miss, or 556,288 bytes for these faces, plus hierarchy and index data.

Before the upholstery changes, the seat had 4,445 vertices and 4,844 triangles. A local A/B build used the same geometry definitions and replaced the body of `shaft` with `b.rod(material, p, q, r, endRadius, sides);` for the control. The resulting mesh held 4,527 vertices and 4,844 triangles. Both builds passed the geometry checks. Timings are wall-clock microseconds for 501 complete seat append operations with warmed vectors per run. Buffer addresses remained stable. Measurements used the stock optimized build on one logical CPU. The surrounding workstation was busy.

| Run order | p50 µs | p95 µs | p99 µs |
| --- | ---: | ---: | ---: |
| Shared parametric rod | 200.01 | 223.57 | 242.82 |
| Analytic shaft | 115.79 | 157.23 | 162.34 |
| Analytic shaft | 117.43 | 159.91 | 177.44 |
| Shared parametric rod | 169.58 | 217.88 | 226.01 |

The current geometry with the new leather pad, hardware and grip measured 175.33 / 191.28 / 234.99 µs p50 / p95 / p99 in a separate run. The long tail varies substantially under concurrent load. Seat construction runs once at startup.

There are no invalid faces. The analytic hood gap at mesh vertices is 18.294 mm. Clipping against the glazing triangles gives 18.242 mm vertical clearance. The conservative hard-cap gap is 11.056 mm. The idealized console opening leaves 1.000 mm, and the guide feet touch the floor. When the pedal height increased, the revised knee pose exposed an outer-leg clash. The pilot now compresses the outside of each trouser leg at the guard and releases that constraint beyond its lip. The GPU check passed for all 25 poses after this change. Its shader uses the same deformation as the game.

### Isolated Vulkan costs

NVIDIA GeForce RTX 4060 Laptop GPU, Vulkan 1.4 with 64-bit timestamps, 1280 × 960 pixels. All values are microseconds. The columns `Control total` and `With seat total` report p50, p95 and p99 for both stages combined. Deltas are enabled minus control medians. Medians are taken independently so stage deltas need not sum to the total. The eye, glance, fin and wing use the game mounts with a 65° vertical field of view. The camera looking down shares the current body's natural occlusion.

| View | Cast Δ | Colour Δ | Control total | With seat total | Total Δ |
| --- | ---: | ---: | ---: | ---: | ---: |
| Eye forward | 18.59 | 0.00 | 58.05 / 63.01 / 64.93 | 76.86 / 82.27 / 119.04 | 18.82 |
| Eye down right | 19.81 | 0.00 | 509.79 / 533.63 / 559.26 | 529.47 / 553.98 / 572.67 | 19.68 |
| Fin | 2.21 | 6.14 | 27.81 / 37.89 / 39.62 | 36.38 / 48.93 / 63.23 | 8.58 |
| Port wing | 2.27 | 4.10 | 29.98 / 40.10 / 40.70 | 36.90 / 49.54 / 52.77 | 6.91 |
| Occupied at 22 m | 2.34 | 4.10 | 32.06 / 41.95 / 42.88 | 38.08 / 50.08 / 51.14 | 6.02 |
| Occupied at 1.62 m | 2.75 | 72.70 | 225.86 / 425.41 / 431.74 | 301.38 / 564.77 / 578.98 | 75.52 |
| Eye aft | 19.39 | 155.65 | 107.20 / 120.38 / 136.58 | 282.37 / 305.34 / 320.10 | 175.17 |
| Eye across shoulder | 18.91 | 108.54 | 136.00 / 146.05 / 171.90 | 263.36 / 277.06 / 300.51 | 127.36 |
| Eye toward knees | 20.29 | 0.00 | 554.78 / 578.78 / 581.66 | 577.18 / 602.30 / 606.30 | 22.40 |
| Eyewear aft | 18.40 | 366.59 | 58.24 / 64.19 / 95.46 | 445.57 / 465.34 / 483.71 | 387.33 |
| Eyewear −150° | 18.43 | 416.77 | 59.36 / 64.67 / 65.73 | 496.48 / 518.46 / 534.34 | 437.12 |
| Eyewear cover | 18.46 | 266.24 | 58.08 / 65.22 / 69.34 | 344.80 / 360.51 / 377.66 | 286.72 |
| Eyewear down aft | 19.10 | 393.22 | 181.02 / 191.20 / 206.72 | 595.74 / 623.39 / 635.07 | 414.72 |
| Eyewear side | 18.46 | 23.55 | 57.54 / 64.45 / 67.01 | 99.62 / 114.18 / 117.60 | 42.08 |
| Empty, three-quarter | 2.88 | 112.64 | 10.34 / 10.94 / 16.38 | 125.95 / 133.47 / 134.43 | 115.62 |
| Empty, rear | 3.01 | 105.47 | 10.30 / 10.88 / 11.01 | 118.98 / 129.12 / 155.33 | 108.67 |
| Head pad at 0.70 m | 3.14 | 239.62 | 10.72 / 12.64 / 12.93 | 252.70 / 309.66 / 315.26 | 241.98 |
| Thigh guard at 0.87 m | 3.23 | 412.67 | 12.10 / 12.86 / 13.73 | 428.86 / 462.27 / 472.06 | 416.77 |
| Fig. 1 front | 3.17 | 76.80 | 11.42 / 12.16 / 12.48 | 90.59 / 98.50 / 112.19 | 79.17 |
| Fig. 7 side | 3.07 | 115.71 | 10.85 / 11.65 / 33.76 | 128.90 / 138.24 / 142.14 | 118.05 |

Most geometry is hidden or clipped in forward flight. In close inspection the visible area and surface shading dominate. These numbers include any change in pilot shadows and overdraw. Individual contributions around one microsecond approach the observed colour timestamp granularity. This is a local component test without terrain, canopy or enclosing fuselage. Full-frame costs should be measured from the game.

### Running the study

Run the following from the repository root with the usual engine dependencies, including the enamel map. The Python registration check is optional and needs NumPy and SciPy. It consumes only the numerical annotations.

```sh
make -s -j2 -f Makefile -f research/seat/lab.mk BUILD=build-seat \
    build-seat/seat build-seat/seat-fabric build-seat/seat-fit build-seat/seat-bench
mkdir -p .cache/seat/final
build-seat/seat --time
build-seat/seat-fabric --time
tools/validate build-seat/seat-fit
tools/validate build-seat/seat-bench .cache/seat/final
build-seat/seat-bench .cache/seat/final --time
python3 research/seat/fit.py
```

For direct comparison the two diagnostic views retain the camera poses estimated before the pad revision. The table above refits both photographs to the new pad landmarks. The `plate` inspection image uses the front scan's pixel coordinates without a shift. In `barostat`, rows are shifted up by 384 pixels from the starboard scan. Both cameras are exclusive to the test executable. The other views include close details, the occupied seat, the fin and wing mounts, and a downward glance from the pilot eye.
