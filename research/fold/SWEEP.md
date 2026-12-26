# Coupling the fictional sweep drive to the locked Wyvern fold

The game adds an imaginary boost drive to the Westland Wyvern S.4. Its two [historical wing joints](README.md) stay locked. The small vertical bearing between them, the deforming wing and the Mach 3 capability are design inventions. No historical Wyvern photograph shows this drive. The model describes visible parts in a game and makes no structural, airworthiness or supersonic performance claim.

## Why these parts?

The [1969 sliding wing pivot patent](https://patents.google.com/patent/US3451646A/en) describes vertical pivot hardware, upper and lower lugs and a fairing. The [MIT F-111 case study, pp. 16–17](https://ocw.mit.edu/courses/16-885j-aircraft-systems-engineering-fall-2004/890c513e968a82107d00a7629db6b1c7_f_111_final_b_42_86.pdf#page=16) discusses hydraulic actuation and the need to keep contaminants out of the bearing. The [1965 swept wing closure patent](https://patents.google.com/patent/US3175791A/en) shows the separate problem of closing a gap in the streamwise surface as a rigid panel changes angle.

A cut through the Wyvern mesh near the fold would demand clearance for both edges. At 15° the leading edge at that station would move out by approximately 202 mm and the trailing edge in by 510 mm. A circular cover by itself cannot close that opening. The [NASA ACTE demonstration](https://www.nasa.gov/reference/acte/) and [DLR morphAIR flight tests](https://www.dlr.de/en/latest/news/2026/dlr-tests-shape-shifting-wings-in-flight) show continuous control surfaces using compliant materials. The [HyTEM test paper](https://elib.dlr.de/216558/1/SMART_2025_125_Rev1.pdf) discusses flexible skin on a small trailing edge. Those experiments motivate the appearance of a continuous skin here. They provide no validation of this aircraft's much larger deformation or speed.

The [fitting generator](../../engine/fold.cpp) creates a pressed mounting flange that follows the curved airfoil up to a horizontal race. The dark annular seal has two raised lips. Five low screw heads hold the plate, two shoulders limit the key's travel, and a sealed plug with a captive hexagon closes the lower face. The dark steel cap, alloy bolt and raised ochre key turn as one rigid unit. The key is part of the mesh and casts a shadow. Nothing is drawn on the camera image. The conventional pin retainers, jack cover, lock fittings and three unlit indicators keep their original positions.

## Motion and clearance

The [sweep constants](../../engine/sweep.inc) and [CPU functions](../../engine/sweep.hpp) define a vertical pivot at (±2.65, 0.56) m, 28.35% of the 2.748312 m local chord. Part 19 rotates clockwise when viewed from above the starboard wing and counterclockwise on the port wing. The key tip traces 20.682 mm at a 79 mm radius through 15°. The angle tracks the deployment fraction in [flight.cpp](../../engine/flight.cpp). The pilot's surge command deploys the drive over 1.15 s. Release retracts it over 0.72 s, or 0.32 s with the brake pressed.

The 92 mm mounting skirt ends 18 mm inside the continuous transition. In local coordinates with x positive outboard, rotation by −a starts at x = 2.76 m and reaches the full angle at 3.80 m. The rotating cap bypasses this interpolation. For a smooth skin with a dependent only on x, the planar Jacobian determinant is `1 + (y − 0.56) da/dx`. The cubic smoothstep has slope at most 1.5 over its unit interval. The undeformed skin has y ≥ −1.41 m throughout the transition. A lower bound for the determinant at full deployment is therefore `1 − 1.97 × (π/12) × 1.5 / 1.04 ≈ 0.256`. This checks local orientation of the continuous planform. The actual triangles still need checking because the first span interval straddles the transition.

The [CPU test](../../tests/fold.cpp) measures the uploaded float geometry. It recovers the key's width, projects both fixed stops into the key frame, and checks all angles analytically. For each stop vertex (x, y) relative to the pivot, the transverse projection is `x sin(a) + y cos(a)`. Its derivative stays positive throughout travel because `x cos(15°) > |y| sin(15°)` at every corner. The two limiting positions are therefore at opposite ends of travel. The test verifies the signs on each stop triangle and checks the lower fixed surfaces against the underside of the key.

The seal opening must remain covered at every rotation. The minimum radius of a supporting line of the cap is at a chord midpoint. For a regular 24-sided cap the predicted overlap in millimetres is `0.85 × 57 × cos(π/24) − 46 ≈ 2.036`. The test uses the packed edges and the largest measured radius on the seal's inner ring. It also recovers the cap crown clearance at 61 positions per vertex. A separate attachment test moves the full wing mesh and checks triangle intersections and plate penetration at 0°, 7.5° and 15°.

| Measurement on both wings | Result |
|---|---:|
| Minimum clearance from key to either stop | 1.877 mm |
| Minimum vertical gap between key and fixed lip | 1.500 mm |
| Minimum radial overlap | 2.035 mm |
| Least sampled crown height over the wing | 10.480 mm |
| Largest local surface shift below a plate at 7.5° / 15° | 0.028 / 0.056 mm |
| Least skirt penetration at 0° / 7.5° / 15° | 1.863 / 1.861 / 1.858 mm |
| Unattached indexed pieces at each of those poses | 0 of 160 |
| Degenerate or reversed triangles | 0 of 3,976 |

The test exercises the neutral control surfaces. The drive is forward of the moving brake and inboard of the aileron. AddressSanitizer and UndefinedBehaviorSanitizer passed. Internal actuators and hydraulic loads are outside the visual model.

## Rendered motion

The [inspection harness](measure.cpp) holds the aircraft and two overhead cameras in fixed poses. It samples `airView(frame).boost` from the real surge command at ticks 0, 69, 138, 207 and 276 of a 240 Hz flight integration. Both wings are then rendered through the normal vertex and fragment shaders. A fixed outer sector in the native 1920 × 1080 readback isolates the ochre key. The angle of its colour centroid measures rotation relative to the outboard axis on each side. The pixel test fails if the key disappears or the measured direction is more than 0.35° from the commanded angle. This checks travel and handedness at normal incidence. The near-field cross-light view and the moving port camera are separate inspections.


## Incremental cost

| Both wings | v0.1.0 locked joints | With fictional drive | Change |
|---|---:|---:|---:|
| Vertices | 2,087 | 2,801 | +714 |
| Indices | 9,000 | 11,928 | +2,928 |
| Triangles | 3,000 | 3,976 | +976 |
| Device mesh payload | 136,176 B | 182,160 B | +45,984 B |

The cap, bolt and key together use 70 moving vertices per wing. The static plate, seal, stops, fasteners and lower cover use another 287. The earliest prototype used a fifth seal ring, later removed because its return edge was hidden. That saves 48 vertices, 96 triangles and 3,456 B across the two installations. A cheaper version with 16 samples on the upper seal and a reduced lower cover had visibly faceted edges in the inspection views. The retained 24 samples reduce the outer skirt's maximum radial deviation from 1.77 mm at 16 samples to 0.79 mm. The small inner and underside fittings use six or twelve samples.

The drive reuses the aircraft's paint, vertex layout, transfer field and draw commands. The [upload](../../engine/aircraftlight.cpp) has one additional 34,272 B of vertices and 11,712 B of indices in each of the host mesh, temporary staging and final device payloads. Two complete geometry reads would consume another 91,968 B per frame. Actual hardware traffic depends on culling, cache residency, vertex reuse and the passes active in the view. A valid [lighting cache](../../engine/aircraftlight_cache.hpp) stores 714 additional words, or 2,856 B. Its extra brake fields do not apply to part 19. Directional visibility is baked in the neutral pose and rotates with the cap. The sun shadow pass sees the moving mesh. The bake approximates changes to occlusion between the stationary seal and the turning key.

The benchmark builds the whole aircraft twice. The reference links only the fold generator from v0.1.0. Both aircraft use the same fully deployed outer wing and the same deformation shader. This isolates the incremental hardware geometry. It excludes the cost of the general boost algorithm. The [method and hardware](README.md#cost-and-reproducibility) follow the original test with 1,024 paired measurements per view. The port camera now follows the swept panel. Values are empirical quantiles in microseconds on the shared machine.


## Run locally

The [optional harness](measure.cpp) uses the normal game renderer and the production [sweep shader](../../shaders/sweep.glsl). It needs the local terrain and material assets. The CPU check is included in `make check`. The timing target uses a scratch copy of the original released generator from this repository. Only the bench target requires the v0.1.0 git tag. On this shared development machine use the hardware queue as shown. Elsewhere omit `.cache/reserved` and select a suitable CPU.

```sh
mkdir -p .cache/fold
.cache/reserved make BUILD=build-fold -s -j2 -f Makefile -f research/fold/lab.mk \
    build-fold/fold build-fold/wyvern build-fold/fold-gpu
.cache/reserved taskset -c 14 build-fold/fold
.cache/reserved taskset -c 14 build-fold/wyvern
.cache/reserved tools/validate build-fold/fold-gpu sweep .cache/fold/live

git show v0.1.0:engine/fold.cpp > .cache/fold/released.cpp
.cache/reserved make BUILD=build-fold -s -j2 -f Makefile -f research/fold/lab.mk build-fold/fold-boost
.cache/reserved taskset -c 14 build-fold/fold-boost
.cache/reserved taskset -c 14 build-fold/fold-boost control
```

The sweep check writes ten overhead views and two inspection views. The renders contain terrain adapted from [© Kartverket, CC BY 4.0](../../assets/SOURCES.md). The camera, readback and pixel checks are confined to the lab executable.
