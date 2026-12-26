# Wyvern S.4 cockpit flight controls

## Historical evidence

The Air Ministry [catalogue entry](https://raes.soutron.net/Portal/Default/en-GB/RecordView/Index/53896) identifies A.P. 4272C. I used [Part I](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p1.pdf) and [Part VI](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p6.pdf) of the 1955 second edition. Measurements below use the 975 × 777 and 777 × 975 page renders of Figs. 2 and 1. The clearer [1953 first edition, Part VI](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed1/ap4272c-pn-ed1-p6.pdf) resolved the lettering along the throttle arc, paired lids and asymmetric guard around the grip button. The model contains original geometry. The scans stay outside the assets.

- Part I §§17, 19, 20 put a pneumatic wheel brake lever on the forward face of the stick, use pedal travel for differential braking, place a reach-adjustment wheel between the pedals and describe a hinged upper column. The locking-gear drawing on p. 19 shows the deep casing under the joint. The handbook takes precedence over item 61 of a later [cutaway](https://aviadejavu.ru/Site/Arts/Art62350.htm) on the brake arrangement.
- Fig. 2 shows the grip stem from about (472, 434) to (458, 347), 29 to 33 px wide. The flange is about 54 px wide and the shoulder of the head about 40 px. The apparent slope toward port is 0.16. Measured on the mesh, two sections straddling the glove centre have 7.5 mm lateral offset over 49 mm height, or 0.153. The [RAF Museum](https://www.rafmuseum.org.uk/blog/identifying-historic-aircraft-joysticks/) publishes a [period Dunlop drawing](https://assets.rafmuseum.org.uk/app/uploads/2021/04/Dunlop-Venom.jpg) with the flared collar, textured grip and covered head. It depicts related Venom and Javelin hardware. Details invisible in the S.4 photographs remain estimates.
- Fig. 1 places the H.P. cock (#8, light knob) and friction damper (#9, dark handle) on the inboard side of the throttle. The housing rises in a large arc and the handle has a stepped cylindrical profile with an end button (#13). Part I §§6 and 8 give the gate markings and identify a single combined power control.
- Fig. 2 shows paired lateral links, pale toe bars about 77 px wide and 17 px high, dark cheek plates about 60 px high, four dark apertures on each tread and long flat heel runners. The bar centres near (359, 506) and (598, 502) are about 239 px apart. The ratio of bar width to separation is 0.322 in the photo and 84/260 = 0.323 on the mesh. The cheek plates clear a wider 105 mm boot.

## Runtime model

`engine/column.cpp` implements `fly::wyvern::controls(Builder &)`, declared in `engine/cockpit.hpp`. The control assembly shares the opaque cockpit pass, material palette, glyph atlas, index buffer and immutable vertex buffer. The aircraft builder generates the geometry once. The pilot and controls use the same motion functions in `shaders/cockpit_motion.glsl`.

| Part | Centre in body metres | Motion |
|---|---|---|
| 3 | (0, .145, 1.097) | .600 m stick. Positive roll moves the grip 72 mm right, positive pitch 68 mm aft |
| 4 | (−.292, .056, 1.002) | .140 m power lever. ±77 mm fore/aft, about ±33.37° from vertical |
| 5 | (±.130, .552, .461) | ±53 mm opposing pedal travel. Contact plane pitched forward .34 rad |

Both levers use a shortest-arc rotation from vertical, so hinges, grips, material normals and fasteners move together. The toe bars slide through a covered central linkage. The brake lever, folding joint, reach adjuster, H.P. cock and other secondary controls are static details. The power lever's travel covers the two flight gates. Ground idling lies beyond the aft flight gate.

### Command versus shaft output

Originally the power lever followed engine spool changes, so even the pilot's hand lagged the commanded motion. The integrated flight model now exposes `Airframe::lever` and `AirView::lever` before the engine lag. The shader receives the command as the magnitude of `craft.origin.w` minus one. Its sign still selects the camera mode. The shaft signal for the torquemeter remains in `craft.rotors.w`. This uses the existing 128-byte aircraft push constants and the same pilot and lever transform.

A full input reversal test launches at 125 m/s and 1,200 m altitude with cruise assistance disabled. After 48 ticks at 240 Hz the opening lever is at 0.8457 while shaft output is 0.0789. Closing gives 0.1475 and 0.8481. Driving the handle from the shaft signal would place the hand 118.1 and 107.9 mm away from the correct fore/aft position, respectively.

### Registration, visibility and contact

`fidelity.py` projects five manually marked landmarks in the first edition of Fig. 2. The pinhole camera fit uses only six central instrument rims through [the panel audit](../cockpitmatch/project.py). Each number below is a vertical offset in source pixels from a neutral assembly. Positive values are below the photographed feature.

| Landmark | Original | Raised | Range over 15 raised camera and crop hypotheses |
|---|---:|---:|---:|
| Thumb button | 370.5 | 325.0 | 265.1–384.7 |
| Palm flange | 314.1 | 279.4 | 222.7–306.0 |
| Transverse hinge | 341.8 | 316.1 | 266.0–345.5 |
| Port toe bar | 187.5 | 167.0 | 129.9–211.6 |
| Starboard toe bar | 193.7 | 173.3 | 134.9–217.8 |

A 40 mm higher grip and 50 mm higher pedals reduce 2D landmark RMS error from 293.3 to 263.0 px at the original design eye. All 15 camera cases improve. **The remaining vertical discrepancy is substantial** against a 982 × 836 px photograph. Its lens, crop, seat position and control settings are uncertain. This test constrains relative proportions and rules out a precise match. The original, centred eye stays fixed for this comparison.

Large changes that improve a single photograph can hide essential instruments in flight. `sightline.cpp` projects the actual stick and rigid glove triangles onto 192 × 192 sampling grids over each glass disk. With the panel 55 mm aft and 70 mm down, a further 28 mm forward and 30 mm higher grip covers 57.5% of the compass at rest. Full forward movement can cover 19.6% of the artificial horizon. At the selected positions the moving control and glove cover none of the six disks at neutral and full forward pitch over nine roll angles, from the centred eye, the neutral glasses lens (−.069, −.149, 1.539) m and three panned or tilted positions from `eyewear::view`.

The original hinge pins crossed the trouser mesh in 54 of 105 sampled poses. A narrower transverse bearing, a rerouted brake pipe and an adjusted pilot leg profile preserve the fore/aft casing depth. `intersection.cpp` builds a grid of triangles from the articulated legs, then checks triangle crossings, lateral separation samples and heel height. The revised tests report zero stick or rigid right glove crossings in 729 simultaneous pitch, roll and yaw poses, zero power lever or rigid left glove crossings in 81 power and yaw poses, and zero knee contacts with the instrument panels. The minimum sampled lateral stick gap is 14.76 mm. The lowest boot point lies 3.64 mm above the runner top. These are discrete checks. Soft clothing compression, fingers against the intended grasp surfaces, and the unknown interior of the mechanism remain approximate.

## Geometry and cost

[Kerbl et al.](https://markussteinberger.net/papers/ShadingRate.pdf), [AMD's geometry pipeline notes](https://gpuopen.com/learn/mesh_shaders/mesh_shaders-from_vertex_shader_to_mesh_shader/), [NVIDIA's mesh processing study](https://developer.nvidia.com/blog/using-mesh-shaders-for-professional-graphics/) and [Meshoptimizer](https://github.com/zeux/meshoptimizer) discuss batch-local reuse, fetch order and overdraw. Here each short meridian has at most 12 samples. Neighbours share an index strip so the builder can emit adjacent vertices and triangles together without assuming a fixed GPU cache size. The wrapped knurl has a duplicate seam. Each column evaluates its azimuth once, and the implicit profile gradient with the local meridian tangent gives a smooth normal through flares and changing sections. Flat closing lips triangulate without a degenerate pole. Throttle lettering and slot edges follow the same circular guides as the arm, while tread apertures are open geometry.

An early grip-only comparison on the shared machine changed the median time for 241 reconstructions with retained vector capacity from 71.8 µs to 51.1 µs after changing traversal from rings to meridians. The latter also included 12 extra seam vertices. This is a startup measurement, sensitive to clock and scheduling changes. The shipping draw avoids any per-frame CPU rebuilds or uploads.

Final geometry contains 4,396 vertices at 48 bytes and 17,064 indices at 4 bytes, totalling 279,264 bytes of geometry in the shared allocation. That includes static supports, 5,688 triangles, the tread apertures and 40 glyphs. The Ryzen 7 7840HS single-thread rebuild with retained vector capacity took 171.1 / 221.9 / 230.8 µs wall time and 172.1 / 222.8 / 231.8 µs thread time at p50 / p95 / p99 across 241 builds. These measurements exclude allocation, the shared lighting bake and upload.

`controls-gpu` exercises the shipping motion shader at 25 simultaneous pitch, roll, yaw and power combinations, with the camera sign alternating and shaft response deliberately opposite to the command. An independent double-precision quaternion reference checks all 109,900 transformed positions and normals. The maximum position and Euclidean unit-normal errors were 0.062 µm and 5.87×10⁻⁸ on the RTX 4060 Laptop GPU and 0.065 µm and 8.82×10⁻⁸ on Radeon 780M Graphics. Both completed under Vulkan validation and synchronization checks.

`controls-native` renders complete crewed scenes using the engine, shared shading, world, shadows and cockpit geometry. Idle and maximum-power test frames use the same shaft output. The uncrewed geometry studies use the game vertex shader with a separate inspection light, so their material appearance is diagnostic. In flight, the glove covers parts of the gate legends as the lever moves. All game terrain views include adapted data from © Kartverket under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See [terrain provenance](../../assets/SOURCES.md).

GPU timestamp measurements isolate only the controls' index interval at 1280 × 720, with a 1024² shadow map and fresh depth for each draw. Each draw is paired with an empty draw with identical binds, clears and dependencies. Order alternates, with 40 warmups and 160 measured pairs. The real draw shares the rest of the aircraft's passes, depth buffer and shadows. This benchmark overestimates visibility where a glove or a near surface occludes a control and cannot predict whole-game frame time.

RTX 4060 Laptop GPU on Linux with Vulkan 1.4 timestamps, all times in microseconds. The three benchmark poses use the fixed centred camera. The paired median subtracts the matching empty pass before taking the percentile.

| Pose | Stage | p50 | p95 | p99 | Empty p50 | Paired median |
|---|---|---:|---:|---:|---:|---:|
| Forward, 65° | Shadow | 6.14 | 7.20 | 7.52 | 4.10 | 2.53 |
| | Colour | 3.07 | 4.10 | 4.10 | 3.07 | 0.00 |
| | Combined | 9.22 | 10.37 | 10.59 | 7.17 | 2.53 |
| Looking down, 49° | Shadow | 6.14 | 7.07 | 7.36 | 4.10 | 2.37 |
| | Colour | 38.91 | 38.91 | 39.94 | 3.07 | 35.84 |
| | Combined | 45.06 | 45.89 | 46.27 | 7.17 | 38.18 |
| Flight idle, 27° | Shadow | 6.14 | 7.20 | 8.03 | 4.10 | 2.27 |
| | Colour | 40.96 | 40.96 | 41.98 | 3.07 | 37.89 |
| | Combined | 47.10 | 48.16 | 49.02 | 7.17 | 40.10 |

In the forward view all three controls are below the image. A zero median difference in the colour pass is within timestamp resolution. The shadow pass still processes the mesh. The paired median at the closest viewing angle represents about 1.2% of a 3.33 ms frame budget.

## Reproduction

The optional lab makefile keeps the production build unchanged. These are the shared workstation launch commands. The queue wrapper and CPU affinity can be omitted on an independent machine. The projection audit requires NumPy and SciPy. The diagnostic camera named `oblique` uses the real head pivot and spectacles field of view from `engine/eyewear.hpp`.

```sh
mkdir -p .cache/controls
.cache/reserved make BUILD=build-controls -s -j2 -f Makefile -f research/controls/lab.mk \
    build-controls/controls-column build-controls/controls-gpu build-controls/controls-native \
    build-controls/controls-gauges build-controls/controls-intersection build-controls/controls-sightline
.cache/reserved taskset -c 14 build-controls/controls-column timing
env FLY_JOB=cpu .cache/reserved build-controls/controls-intersection
env FLY_JOB=cpu .cache/reserved build-controls/controls-sightline
env FLY_JOB=cpu .cache/reserved build-controls/controls-gauges \
    >.cache/controls/gauges.csv 2>.cache/controls/gauges.log
env FLY_JOB=cpu .cache/reserved python3 -B research/controls/fidelity.py .cache/controls/gauges.csv
env FLY_JOB=cpu .cache/reserved build-controls/controls-native --command
.cache/reserved tools/validate build-controls/controls-gpu .cache/controls/seated-study-
.cache/reserved env FLY_GPU=AMD tools/validate build-controls/controls-gpu
.cache/reserved tools/validate build-controls/controls-native .cache/controls/eyewear-native-
.cache/reserved taskset -c 14 build-controls/controls-native --time
```
