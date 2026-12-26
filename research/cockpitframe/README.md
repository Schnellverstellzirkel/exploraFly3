# Wyvern S.4 cockpit structure and side controls

The aircraft builder calls `fly::wyvern::cockpitframe(Builder &)` from [cockpit.cpp](../../engine/cockpit.cpp). [cockpitframe.cpp](../../engine/cockpitframe.cpp) appends an opaque, stationary assembly to the existing indexed aircraft mesh. All construction happens at aircraft creation. There is no separate per-frame allocation, texture upload, draw, compute dispatch or maintenance of a second mesh. The shared aircraft shadow and cockpit draws both process the extra indices.

## Historical and geometric evidence

* The [Air Ministry's A.P. 4272C first edition, part VI](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed1/ap4272c-pn-ed1-p6.pdf) has the clearest side photographs. Figure 1 shows the port trim wheel, H.P. cock, pitch controls, hood release, air position indicator and thermometer. Figure 3 shows the lighting panels, hood crank, radio and cream first-aid case. Figure 2 exposes the pierced web and an open tunnel behind the flying panel. A first version left a broad support across this opening. The replacement transfers the panel loads to the sides with a narrow crossmember and oblique stays, leaving the pedal linkage visible below.
* Compare [the second edition photographs and keys](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p6.pdf) with [part I of that edition](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p1.pdf). The callout numbers change. Sections 3–4 and 8–11 cover the transfer selector and engine controls, 15–16 the breaker and port hand pump, 22–31 the trim, flap controls and wing-fold interlock, 33–35 the sliding hood and vents, 39–43 oxygen and lamps, and 47–51 navigation and radio. The hood placard uses the written 205-knot limit in [part II, §67(v)](https://scottbouch.com/rtfm/uk/sequential/ap/4272/c/pn/ed2/ap4272c-pn-ed2-p2.pdf). The last numeral in the photograph is ambiguous.
* [Mike Badrocke's S.4 cutaway in Air International](https://aviadejavu.ru/Site/Arts/Art62350.htm) informs the rake of the aft structure behind the seat. The [contemporary A.P. 4360A, §41](https://scottbouch.com/rtfm/uk/sequential/ap/4360/a/pn/ed2/ap4360a-pn-ed2-p1.pdf) describes the two ten-channel selectors and relay switch on related naval radio equipment. Their exact physical form and legends on this airframe remain estimates.
* The geometry and markings are original. No scan or photographed instrument appears on a surface. The two port gauges reuse the main panel's procedural face atlas and physical bezels. Internal wiring routes, mount depths, casing profiles and material colours are reconstructions. The side switches are static visual controls. The light fittings share mounting points with the instrument illumination system. The model omits operational armament. The throttle, pedals, control column, seat, pilot, framed canopy and primary instruments are separate assemblies.

The body axes in metres point to starboard, forward and up. The upper return follows `railPoint(y)` on both sides, with the hood tags following the roller slope. The wall narrows toward the pedals and the aft bulkhead. The lightening holes open through a formed web into a recessed bay. The oxygen outlet reaches the pilot hose at (+.228, −.086, .930). The floor is at .292 under the raised runners. The shelves end at .824 and the port power quadrant sits on a .850 pad. The .221 m half-clearance at the shelves widens at the pad and recessed instrument bay to clear a bent knee.

## Photographic registration

[plates.py](plates.py) records manual landmark observations in native first-edition scan pixels. It fits position, yaw, elevation, bank and focal length independently on each side with a square-pixel pinhole projection. The centre of each photo crop is fixed. Two stations on the canopy runner constrain a line fitted to the four observed roller centres. The local 3D controls remain fixed during each solve. The [photogrammetry survey by Triggs et al.](https://www.cs.jhu.edu/~misha/ReadingSeminar/Papers/Triggs00.pdf) discusses ambiguities between pose and structure. The bounded camera solve uses [SciPy least squares](https://docs.scipy.org/doc/scipy/reference/generated/scipy.optimize.least_squares.html) with soft L1 loss and a 24 px transition.

| Photo | Picked parts | First median / max | Revised median / max | Median with each tested part omitted from the camera fit, first → revised |
| --- | ---: | ---: | ---: | ---: |
| Port, about 1008 px wide | 12 | 81.1 / 177.4 px | 21.9 / 41.5 px | 110.2 → 27.0 px |
| Starboard, about 1205 px wide | 11 | 27.9 / 81.1 px | 16.9 / 37.2 px | 52.0 → 26.0 px |

The largest corrections moved the spring trim switches under the H.P. cock, put the starting pitch button ahead of the damper, put the handwheel into the inboard side of the shelf, reoriented the winding crank, and attached the safety placards above the rollers on the revised canopy rail. The two assemblies use their respective roller locations. The same historical views informed the reconstruction, so these numbers quantify registration on those views. They cannot establish true dimensions. One or more camera bounds are active for every fit. The largest omitted-part residual on starboard is about 98 px. Lens distortion, scan deformation, part occlusion and imprecise picks remain unmodelled.

The centres of the hood placards were excluded from the camera solves. Their signed horizontal and vertical errors changed from (+43, +173) to (−12, +10) px on port and from (−94, +122) to (−8, −26) px on starboard. Their chief diagnostic value was identifying a mounting surface on the wrong side of the rollers.

The optional camera output drives the test renderer directly, including bank and focal length. A scan point maps to a 1920 × 1080 test frame by adding (960, 540) and subtracting the assumed photo centre, (1556, 514) for Fig. 1 or (1505, 511) for Fig. 3. No image warping is involved. A stick or thigh guard can obscure a projected landmark. Use an isolated tub render to inspect the hardware behind it.

## Contact and topology checks

[The CPU test](../../tests/cockpitframe.cpp) validates finite positions, unit normals, winding, index coverage, material consistency, envelope containment and builder state restoration. It casts 2,160 enclosure rays from three eye positions. These rays sample three rings in the lower cockpit. They do not prove watertightness. The moving throttle is checked against static triangles using two finite cylinders for its barrel and end controls. The test clips triangles to the end planes and checks their perpendicular projections, including faces that contain the projected axis. It inflates the radius by half the sample arc length over 161 angles, then bisects the additional axial and radial margin. This bound applies to the modelled grip.

The final mesh had zero unused vertices, zero invalid triangles, no measured skin penetration and zero missed enclosure rays. The computed grip clearance lower bound was 4.835 mm. All 12 bounded rays from the hood fastener and bracket locations reached the separate [framing mesh](../../engine/framing.cpp) within their backing depth. The rail itself is absent from the isolated timing images, so the corresponding fittings appear suspended there.

[The limb test](../../tests/cockpitframe_clearance.cpp) runs the production [pilot skinning](../../shaders/aviator_motion.glsl) through the existing test compute shader across a 7 × 7 pitch/roll grid and 49 independent travel samples each for throttle and pedals. A spatial grid rejects disjoint triangle pairs before strict segment crossings using the [Möller–Trumbore test](https://my.eng.utah.edu/~cs6958/papers/MT97.pdf) in both directions. It checks articulated limbs against the tub. Coplanar contact, complete containment without surface crossings, and unsampled intermediate poses are outside this test. After the pedal height changed, garments intersected 326 frame triangles on the port side. Recessing the gauge and flap housings, moving the throttle pad edge outward 4 mm and relocating the hand pump cleared all 49 tested poses.

## Rendering and cost

The conduits reuse the aircraft builder's double-reflection frame transport described by [Wang et al.](https://i.cs.hku.hk/GraphicsGroup/publications/pdf/Computation%20of%20rotation%20minimizing%20frames.pdf). Formed panels use an open back on a supporting surface. Turned switches share vertices around their sides, separating the planar cap normals and a texture seam only for knurling. Exposed controls, hoses, knobs, legends and case lids precede the larger backing surfaces. This preserves neighbouring indices within a part and gives early depth rejection a chance to skip hidden fragments. [Kapoulkine's locality experiments](https://zeux.io/2024/04/09/meshlet-triangle-locality/) and [Khronos' rendering guide](https://docs.vulkan.org/guide/latest/tile_based_rendering_best_practices.html) explain why hardware and workload affect ordering. This renderer uses ordinary indexed triangles. The measurement below is specific to this workload.

[The isolated GPU test](../../tests/cockpitframe_gpu.cpp) runs the production shaders, cockpit geometry, directional aircraft visibility bake, letter and dial atlases, enamel texture, 1024² shadow map and sky. A neutral throttle and fixed daylight are used for timed views. The scene excludes the outer hull, pilot, glazing and terrain. It uses the engine's sky fallback for the surroundings texture. Shading and visibility differ from full flight. The colour comparisons share a full shadow map and vertex lighting, with the tub omitted only from the timed draw. The shadow measurement is a separate depth draw. The comparison variants reverse the tub's triangle sequence or sort triangle centres by squared distance to the nominal eye. These extra index copies and the sort exist only in the test. Each mode receives 120 timestamp intervals after five warm-up batches, rotating order within 24 measured batches. The intervals include depth reset, pass setup and draw. They exclude display conversion and readback. Timing tails on this shared machine include other activity.

### Measurements on 26 December 2026

The mesh adds 12,383 vertices at 48 bytes and 32,949 indices at four bytes, totalling 726,180 bytes in the aircraft buffer for 10,983 triangles. This is the stored payload. Caches, replay, raster coverage and early rejection affect actual memory traffic. On a Ryzen 7 7840HS pinned to CPU 14, 201 builds with preallocated output vectors took 0.244 / 0.260 / 0.355 ms at p50 / p95 / p99. Aircraft upload and lighting precomputation are separate startup work.

Vulkan timestamps in microseconds on the RTX 4060 Laptop GPU at 1920 × 1080 with validation disabled follow. Both the clearance and graphics tests also passed with validation enabled.

| View or stage | No tub p50 | Normal p50 | Normal p95 | Normal p99 | Reversed p50 | Sorted p50 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Forward | 103.42 | 104.45 | 109.18 | 110.05 | 105.47 | 104.45 |
| Shadow | 13.31 | 16.38 | 16.38 | 19.90 | 15.36 | 16.38 |
| Flying panel close-up | 311.30 | 419.84 | 439.30 | 937.98 | 454.66 | 419.84 |
| Port shelf | 123.90 | 297.98 | 301.86 | 407.55 | 358.40 | 290.82 |
| Starboard shelf | 107.52 | 289.79 | 294.85 | 742.40 | 381.95 | 286.72 |
| Pedals | 166.91 | 352.26 | 371.71 | 371.71 | 447.49 | 355.33 |

Forward and shadow medians grew by roughly 1 and 3 µs in this run. The pedals view, where the tub covers much more of the screen, grew by about 185 µs. The authored order saved 60 and 92 µs on the two shelf views against reversed triangles. The full triangle sort improved these views by another 7 and 3 µs and lost 3 µs at the pedals. The fixed control-first ordering needs no runtime sort and keeps adjacent primitives together. Differences of a few microseconds are vulnerable to run-to-run variation. Shared-machine p99 readings varied substantially. These isolated draw timings cannot predict whole-game frame rate.

## Reproduction

Run from the project directory after preparing the normal Vulkan toolchain and assets. The private make fragment adds only test targets. Python with NumPy and SciPy is needed for the optional photo fit. The output directories contain engine renders for inspection. Use the validation wrapper for correctness runs, then time with layers disabled.

```sh
out=.cache/cockpitframe/check
mkdir -p "$out" "$out/isolated"
make -s -j2 -f Makefile -f research/cockpitframe/lab.mk BUILD=build-cockpitframe \
  build-cockpitframe/cockpitframe build-cockpitframe/cockpitframe-clearance \
  build-cockpitframe/cockpitframe-gpu
python3 research/cockpitframe/plates.py --cameras "$out/cameras.txt"
build-cockpitframe/cockpitframe
tools/validate build-cockpitframe/cockpitframe-clearance
tools/validate build-cockpitframe/cockpitframe-gpu "$out" assembled "$out/cameras.txt"
build-cockpitframe/cockpitframe-gpu "$out" assembled "$out/cameras.txt"
build-cockpitframe/cockpitframe-gpu "$out/isolated" isolated "$out/cameras.txt"
```

The assembled comparison assumes the tub is the last indexed block in `Builder::cockpit` and verifies the entire suffix before measuring. A separate complete-flight check with `look` uses terrain adapted from © Kartverket under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See [asset provenance](../../assets/SOURCES.md).

The two installed views include glazing, the canopy rail and the pilot. They show the attachment of the hood placards and handles under different sun angles. The pilot's shoulder and harness obscure some of the lower controls at idle. The isolated views above expose those parts.

```sh
make -s -j2 BUILD=build-cockpitframe build-cockpitframe/look
build-cockpitframe/look "$out/installed-port.png" 7200 9690 680 0 0 0 18 64 54 \
  1536 168 12 864 assets/fjord.efh 0 0 0 0 0 1100 cockpit -63 -40
build-cockpitframe/look "$out/installed-starboard.png" 7200 9690 680 0 0 0 320 55 54 \
  1536 168 12 864 assets/fjord.efh 0 0 0 0 0 1100 cockpit 63 -40
```
