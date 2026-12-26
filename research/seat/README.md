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
| [Ch. 6 fig. 1, front](https://scottbouch.com/rtfm/uk/sequential/ap/4288/n/v1/s6/ap4288n-v1-s6-c6.pdf#page=2) | 1016 × 1440 | 14 | 15.49 | 18.69 | 21.15 | 25.78 |
| [Ch. 3 fig. 7, starboard unit](https://scottbouch.com/rtfm/uk/sequential/ap/4288/n/v1/s6/ap4288n-v1-s6-c3.pdf#page=6) | 931 × 1320 | 18 | 16.64 | 24.66 | 20.80 | 28.97 |

Both fits approach the weak-perspective limit of the chosen range. The second reaches the elevation bound too. The derived poses are inspection aids. The front test covers approximately 621 px of the seat. The largest front discrepancy is the top of the pack, about 35 px. The witness is unloaded, carries the older footrests, and has an unknown setting within 4 inches of pan travel. The largest side discrepancy is the upper shackle at about 73 px. Raising it by the corresponding projected amount would exceed the available hood space. The scanned marks have ambiguous depth, particularly the shackle and the handle. The helmet, cockpit and glazing constrain the physical installation. The measurements are sparse registration errors on drawings and scans used to refine the model. They do not establish exact dimensions, colour agreement or a dense image match.

## Checks and performance method

* `tests/seat.cpp` checks material boundaries, finite unit normals, winding, index validity, state restoration, budget, the actual openings on both guards and the floor and console limits. For the hood it reports both a vertex comparison against the continuous loft and a measurement against the triangles returned by `Builder::glazing`. [Successive half-plane clipping](https://www.cs.helsinki.fi/group/goa/viewing/leikkaus/intro2.html) retains the seat height on the projected overlap of each pair. The difference in height between the two planes is affine over that overlap. Evaluating it at all resulting corners includes the edges between original vertices.
* The helmet check bounds the support of every hard-cap vertex through arbitrary yaw and tilt up to ±0.153 rad about (0, −0.25, 1.425). Cauchy–Schwarz bounds the rotated horizontal components. Each seat triangle must separate from the resulting envelope along one of 91 axes or vertically below it. The resulting gap is a conservative lower bound for the hard cap. The test does not model soft garment pressure.
* `tests/seat-fit.cpp` checks the hard seat against the tub, canopy frame and neutral controls with explicit contacts for the floor and rear mounts. It then uses `pilot-check.comp` to skin the moving limbs at 25 poses, covering a 5 × 5 pitch and roll grid, pedal commands from −1 to +1 and five lever settings. Longitudinal bins and bounding boxes narrow the pairs before triangle edge crossings are tested. This test detects strict surface crossings in sampled poses. It omits coplanar contact, cloth, the harness attachments and intermediate poses.
* The implementation follows [GPUOpen's discussion of indexed vertex reuse](https://gpuopen.com/learn/mesh_shaders/mesh_shaders-from_vertex_shader_to_mesh_shader/), [meshoptimizer's locality guidance](https://meshoptimizer.org/) and [NVIDIA's Vulkan performance recommendations](https://developer.nvidia.com/blog/vulkan-dos-donts/). Adjacent rings emit their indices locally. Small tapered shafts without a wrapping chart share the seam. Each spoke uses the unit radial vector plus the shaft vector scaled by the radius difference divided by the squared shaft length, normalized once at both ends. This avoids finite differences on straight tapers. Slotted heads and glyphs reuse the cockpit helpers and atlas. There are no additional game draw calls, shader passes, image assets, per-frame seat updates or per-frame CPU transfers.
* `research/seat/bench.cpp` uses production Vulkan vertex processing, seat and pilot fragments, startup visibility bake, 1024² shadow map, HDR target, enamel and letter atlases and print pass. Inspection uses a neutral backdrop and reflection field, clear weather, a sun at 57° azimuth and 42° elevation, and 950 m origin height. The isolated test excludes the hull, glass, rest of the cockpit, world and temporal processing. Empty and occupied meshes are baked separately. Eye views retain the crew and omit the external head geometry in both draw and cast.
* The timing method follows [Khronos timestamp queries](https://docs.vulkan.org/samples/latest/samples/api/timestamp_queries/README.html) and the [Vulkan profiling guide](https://docs.vulkan.org/guide/latest/profiling.html). After 40 warm-up pairs the bench alternates 161 full and 161 control submissions. The control omits the seat indices in both cast and colour while retaining depth clears, bindings and any pilot. The geometry and visibility bake remain resident. Asset transfer, bake, sky, print, CPU fences and PNG output are outside the measured interval. Stage splits are approximate because the GPU can overlap work. Differences of medians are reported for paired configurations. Timings are local to the test hardware, configuration and shader revision.

## Results and reproduction

On the target Ryzen 7 7840HS, the complete mesh has 4,445 vertices and 4,844 triangles. At 48 bytes per vertex and four bytes per index, it contributes 213,360 bytes of vertices and 58,128 bytes of indices, totalling 271,488 bytes in the aircraft upload. These are payload sizes. Driver allocation granularity, visibility-bake scratch, vector capacity and GPU cache traffic are outside that count. At startup the production visibility baker uses 64 bytes of temporary probe data per face on a cache miss, or 310,016 bytes for these faces, plus hierarchy and index data.

A local A/B build used the same geometry definitions and replaced the body of `shaft` with `b.rod(material, p, q, r, endRadius, sides);` for the control. The resulting mesh held 4,527 vertices and 4,844 triangles. Both builds passed the geometry checks. Timings are wall-clock microseconds for 501 complete seat append operations with warmed vectors per run. Buffer addresses remained stable. Measurements used the stock optimized build on one logical CPU. The surrounding workstation was busy.

| Run order | p50 µs | p95 µs | p99 µs |
| --- | ---: | ---: | ---: |
| Shared parametric rod | 200.01 | 223.57 | 242.82 |
| Analytic shaft | 115.79 | 157.23 | 162.34 |
| Analytic shaft | 117.43 | 159.91 | 177.44 |
| Shared parametric rod | 169.58 | 217.88 | 226.01 |

An independent rerun during the release build measured 144.56 µs p50, 181.12 µs p95 and 695.62 µs p99. The long tail varies substantially under concurrent load. Seat construction runs once at startup.

There are no invalid faces. The analytic hood gap at mesh vertices is 18.294 mm. Clipping against the glazing triangles gives 18.242 mm vertical clearance. The conservative hard-cap gap is 11.056 mm. The idealized console opening leaves 1.000 mm, and the guide feet touch the floor. When the pedal height increased, the revised knee pose exposed an outer-leg clash. The pilot now compresses the outside of each trouser leg at the guard and releases that constraint beyond its lip. The GPU check passed for all 25 poses after this change. Its shader uses the same deformation as the game.

### Isolated Vulkan costs

NVIDIA GeForce RTX 4060 Laptop GPU, Vulkan 1.4 with 64-bit timestamps, 1280 × 960 pixels. All values are microseconds. The columns `Control total` and `With seat total` report p50, p95 and p99 for both stages combined. Deltas are enabled minus control medians. Medians are taken independently so stage deltas need not sum to the total. The eye, glance, fin and wing use the game mounts with a 65° vertical field of view. The camera looking down shares the current body's natural occlusion.

| View | Cast Δ | Colour Δ | Control total | With seat total | Total Δ |
| --- | ---: | ---: | ---: | ---: | ---: |
| Eye forward | 1.06 | 1.02 | 14.34 / 15.07 / 15.36 | 15.87 / 16.67 / 17.89 | 1.54 |
| Eye down right | 1.06 | 0.00 | 196.19 / 197.50 / 203.97 | 197.22 / 199.58 / 209.92 | 1.02 |
| Fin | 1.15 | 3.07 | 23.90 / 24.70 / 30.94 | 28.16 / 29.18 / 29.95 | 4.26 |
| Port wing | 1.06 | 3.07 | 25.50 / 26.24 / 26.75 | 29.38 / 30.11 / 30.62 | 3.87 |
| Occupied at 22 m | 1.06 | 2.05 | 26.11 / 27.42 / 31.55 | 28.93 / 29.86 / 31.20 | 2.82 |
| Occupied at 1.62 m | 1.09 | 41.98 | 139.07 / 144.70 / 153.06 | 181.98 / 190.91 / 216.80 | 42.91 |
| Empty, three-quarter | 3.30 | 70.66 | 9.22 / 9.76 / 10.21 | 83.97 / 85.76 / 119.46 | 74.75 |
| Empty, rear | 3.30 | 88.06 | 9.15 / 9.70 / 10.21 | 99.71 / 102.27 / 123.74 | 90.56 |
| Head pad at 0.70 m | 3.33 | 154.62 | 9.25 / 9.66 / 9.82 | 167.26 / 171.17 / 203.94 | 158.02 |
| Thigh guard at 0.87 m | 2.91 | 176.13 | 7.36 / 9.66 / 9.89 | 186.98 / 245.38 / 282.94 | 179.62 |
| Fig. 1 front | 2.88 | 34.82 | 7.23 / 7.84 / 8.48 | 44.93 / 45.98 / 48.26 | 37.70 |
| Fig. 7 side | 2.78 | 53.25 | 7.23 / 7.81 / 8.10 | 63.23 / 64.51 / 68.93 | 56.00 |

Most geometry is hidden or clipped in forward flight. In close inspection the visible area and surface shading dominate. These numbers include any change in pilot shadows and overdraw. Individual contributions around one microsecond approach the observed colour timestamp granularity. This is a local component test without terrain, canopy or enclosing fuselage. Full-frame costs should be measured from the game.

### Running the study

Run the following from the repository root with the usual engine dependencies, including the enamel map. The Python registration check is optional and needs NumPy and SciPy. It consumes only the numerical annotations.

```sh
make -s -j2 -f Makefile -f research/seat/lab.mk BUILD=build-seat \
    build-seat/seat build-seat/seat-fit build-seat/seat-bench
mkdir -p .cache/seat/final
build-seat/seat --time
tools/validate build-seat/seat-fit
tools/validate build-seat/seat-bench .cache/seat/final
build-seat/seat-bench .cache/seat/final --time
python3 research/seat/fit.py
```

The `plate` inspection image uses the front scan's pixel coordinates without a shift. In `barostat`, rows are shifted up by 384 pixels from the starboard scan. Both cameras are exclusive to the test executable. The other views include close details, the occupied seat, the fin and wing mounts, and a downward glance from the pilot eye.
