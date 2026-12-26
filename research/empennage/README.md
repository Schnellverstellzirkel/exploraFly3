# Wyvern S.4 tail fittings

## Historical constraints

- The Admiralty [A.P. 4272C–P.N., Part I §§16,19,22–25,29](https://www.scribd.com/document/649634498/Westland-Wyvern-Pilot-s-Manual) identifies a torsion-bar spring tab on the **port** elevator, an elevator trim wheel, electrical rudder trim, a retracting tailwheel and a hydraulic hook. [Another scan](https://www.scribd.com/document/646343033/Wyvern-s4-Small) gives the edition and describes the hook indication. The OCR is imperfect.
- Mike Badrocke's [1997 S.4 cutaway](https://aviadejavu.ru/Images6/AN/AN97-1/34-1.jpg), items 94–121 in [Air International](https://aviadejavu.ru/Site/Arts/Art62350.htm), puts trim on the starboard elevator, identifies the rudder tab and mass balances, and locates the hook pivot aft of the two tailwheel doors. [British Aircraft](https://www.britishaircraft.co.uk/aircraft/westland/wyvern/566/) gives forward tailwheel retraction. The main structure is cantilevered. There is no evidence for external tail bracing cables.
- The [four-view in the historical collection](https://maquettes-missiles.blogspot.com/2017/03/le-westland-wyvern.html) gives coarse positions. On [the drawing](https://3.bp.blogspot.com/-SD_EhZAx86o/WNprXeg_ZSI/AAAAAAAAaKs/MpC4kn18so4FVaniMdsGkAxEAKt_JqulgCLcB/s1600/Plan%2B4%2Bvues.jpg) the side-view spinner and aft extreme are near x=662 and 1514 px. Scaling to the game's 12.8778 m puts x=1327–1404 px for the doors near body y=−4.30 to −5.47 m. The registration uncertainty is at least several centimetres. The plan view puts the elevator hinge near y=−6.4 m, and inner trailing-edge tabs at |x|≈0.33–1.45 m. The near-vertical rudder hinge is around y=−6.25 m. [An independent three-view](https://aviationsmilitaires.net/media/views/westland_wyvern_3v.jpg) is a useful shape check, though it differs in tail span and some details.
- [WN334 from below](https://aviadejavu.ru/Images6/MY/MY96-11/11-2.jpg), [VZ749 on deck](https://aviadejavu.ru/Images6/MI/MI98-2/47-2.jpg), [VZ761 from the rear quarter](https://aviadejavu.ru/Images6/MY/MY77-7/50-2.jpg) and [the formation photograph and profile](https://i.pinimg.com/originals/06/25/93/0625935f5c374f888200f94e2defb7dc.jpg) cross-check the restrained contrast of the doors, pale shaft, darker hook head, ventral aerials and auxiliary fin roots. The latter mirror gives no reliable photo credit. Geometry is original, authored in metres. None of the photographs or drawings are part of the renderer.

## Stowed gear and arrester

The paired door leaves use the parent elliptical fuselage sections, displaced along their local section normals. Each seal turns down into the hull. The shaft follows its changing underside with the loft builder's [rotation-minimizing double-reflection sweep](https://www.microsoft.com/en-us/research/wp-content/uploads/2016/12/Computation-of-rotation-minimizing-frames.pdf). A planar arc supplies its own transverse frame for the tapering bill. A closed shoulder joins the round forging to a rounded rectangular shank. Pivot and transverse bosses use indexed terminal discs.

The first channel used a fixed lateral width, a uniform axial grid and four transverse strips. On the narrowing aft ellipse its shadowed surface visibly intersected the body. In the revised chart, the width is the physical chord from the lowest point of each section. With half-width a, vertical radius b and target chord w, solve for k = 1 − cos θ by rationalizing the quadratic.

    k = w² / (a² + sqrt(a⁴ + (b² − a²)w²))

This form avoids subtractive cancellation, keeps a constant distance to the shank and retains a finite centreline. Stations become closer towards the tightest curvature. The contact test samples the full triangles, since a positive separation at all vertices alone does not prevent penetration between them.

The first corrected gear and hook occupied 737 vertices, 960 triangles, 46,896 bytes. At 45 barycentric samples per triangle the closest door and channel margins to the smooth ellipse were 2.419 mm and 0.276 mm respectively. The metric is a first-order signed section distance. It detects the specific contact failure but is neither a proof between samples nor an exact signed distance to the tessellated game hull.


## Control surfaces and supports

The parent [moving loft](../../engine/hinges.cpp) owns the elevator and rudder shells. [The shared hinge definitions](../../engine/hinges.inc) supply the actual three-dimensional axes. Three short capped steel axles per surface follow those lines. The axle radius is bounded by the thinner side of the local airfoil. Low doubler covers sit forward of the motion split. At the stabilizer root, two contact iterations locate each fillet on the elliptical hull and the inclined tailplane. Both faces carry a local reinforcing saddle around each inclined finlet.

The inner trailing panels are a port spring tab, a starboard trim tab and a rudder trim tab. The fittings include raised end eyes and the short external link. The tabs are separate conforming faces above the control skin, with their own seals. The parent skin is still underneath. There is no independent aeroelastic tab state. Tab faces and links ride the parent part, choosing IDs 12–14 for port elevator, starboard elevator and rudder. The span and chord are inferred from the four-view. Fastener placement, link sizes and small bearing details are estimates. No hooks or landing gear are deployed.

A.P. 4272C §79 prescribes neutral trim in the takeoff checks. This is a useful starting point for the visualization. [The VZ749 deck photograph](https://aviadejavu.ru/Images6/AN/AN97-1/37-2.jpg), [the WN334 port view](https://aviadejavu.ru/Images6/MY/MY77-7/52-1.jpg), [John Yoxall’s formation](https://aviadejavu.ru/Images6/MY/MY96-5/13-1.jpg) and [this rear quarter](https://aviadejavu.ru/Images6/MI/MI98-2/37-1.jpg) do not resolve a consistent rest angle. The deck and port views give only about 7–12 pixels for a 150 mm chord. A one-pixel error alone represents roughly 5–8°. Neutral here means a tab faired into the parent profile, which already carries its own incidence. [NACA TN 1670](https://ntrs.nasa.gov/citations/19930082297) and [the NACA investigation of control tabs](https://ntrs.nasa.gov/citations/19930080787) illustrate the sensitivity of these details to geometry and load. They do not provide Wyvern-specific rigging dimensions.

The first 2.4 mm tab lip hid much of its own bevel at grazing angles. Reducing the step to 1.5 mm and running a shallower gasket against the adjacent skin greatly improves visibility at fixed geometry cost. The two millimetre scales refer to the model’s surface overlays. The actual Wyvern assembly tolerances are unknown. Single-sample close-ups can still break a subpixel seal into short segments at grazing incidence.

## Registered photographs

[PoseLib](https://github.com/PoseLib/PoseLib/blob/master/PoseLib/robust/estimators/absolute_pose.h) supports robust absolute pose, and [FocalPose](https://openaccess.thecvf.com/content/CVPR2022/papers/Ponimatkin_Focal_Length_and_Object_Pose_Estimation_via_Render_and_Compare_CVPR_2022_paper.pdf) explores learned joint focal-length and pose recovery. Here the references include different aircraft, stores and markings. A small explicit geometric fit makes the ambiguous annotations and the held-out parts inspectable.

[registration.py](registration.py) estimates three rotation coordinates, projected origin, projection depth and focal length. Eight starts use a soft L1 penalty with a 3 or 4 px transition. It presumes square pixels, a centred principal point and no distortion. The resulting camera goes straight into the Vulkan scene. There is no crop, photo texture, screen-space alignment or image warp. These are native renders of the current VZ749 configuration. The historic airframe used for these two checks is WN334.

| Photograph | Anchors | Anchor RMSE | Held-out RMSE | Including ambiguous anchors in fit |
| --- | ---: | ---: | ---: | ---: |
| [Underside](https://aviadejavu.ru/Images6/MY/MY96-11/11-2.jpg), 648 × 564 | 13 | 3.385 px | 4.319 px across ten details | 3.483 px |
| [Port](https://aviadejavu.ru/Images6/MY/MY77-7/52-1.jpg), 1229 × 434 | 12 | 5.856 px | 5.380 px across two details | 3.780 px |
| Port with underwing ring constraint | 15 | 5.974 px | 5.302 px across two details | 3.816 px |

The underside camera solves to 1617 px focal length, 19.79° vertical field. Held-out observations include both door ends, the pivot and bill, both outer hinge ends and four tab corners. The largest residual is the hook bill at (+7.19, +2.97) px. From the port angle the same bill projects (−6.69, −0.91) px from the observed one. Moving it axially to agree with one view would worsen the other. The paired evidence supports keeping the current stowed length. A different principal point, focal estimate or label could change these values, especially in the nearly side-on port photo. The errors measure landmark alignment. They cannot establish colour, exact silhouette, wear or correct trim under load.

### Underwing cross-check for the livery

[roundels.py](roundels.py) independently fits the [Type D ring proportions](https://www.ipmsottawa.com/files/RAF_Roundels_1939-1945.pdf) in each photograph. A shared ellipse describes all three rings. Four grey levels and scan blur are nuisance parameters. A second fit projects 128 outer-ring samples through the estimated camera, taking their individual heights from the same wing chart as the renderer. The column of ranges comes from re-solving after dropping each camera landmark once. These ranges measure sensitivity to individual points. They do not quantify systematic measurement uncertainty.

| Photograph | Ellipse semiaxes, px | Centre x, y, m | Equivalent diameter | One landmark out |
| --- | --- | --- | --- | --- |
| [VZ749 formation](https://i.pinimg.com/originals/06/25/93/0625935f5c374f888200f94e2defb7dc.jpg), starboard | 28.68, 10.46 | +4.766, +0.166 | 32.02 in | 31.47–33.21 in |
| WN334 port | 19.55, 18.53 | −4.774, +0.063 | 31.90 in | 31.80–32.03 in |
| WN334 starboard | 17.21, 12.14 | +4.831, +0.159 | 31.16 in | 30.98–31.31 in |

The 14-point VZ749 pose has a 10.40 px anchor RMSE, with uncertain wingtip and fold locations. It uses only the formation photograph on the lower portion of the source. Its assumed principal point is centred on that portion. The WN334 pose gives an independent scale check. Together these suggest an underwing diameter near 31–32 in at about 4.8 m from the centreline. The observations do not establish an upper-wing size or exact service specification.

The port view exposes a limitation of calibrating from points close to the fuselage. Even with the bill within 7 px, the wing roundel centre projects 40.74 px from its observed position. An alternate camera solve uses the port roundel dimensions estimated from below, adding the near-profile ellipse centre and approximate major-axis endpoints as anchors. That changes the focal estimate from 2,422 to 1,735 px and brings the centre within 0.77 px **in the fit**. The two held-out hook points remain within 5.31 px RMS. This second registration is preferable for visual comparison of the whole aircraft. It depends on both photographs.

The [airframe survey](../fuselagefit/) separately measured the upper-wing placement with [an aircraft carrying tip tanks](https://aviadejavu.ru/Images6/AI/AI56-11/24-1.jpg), [VZ762](https://aviadejavu.ru/Images6/MM/MM-194/0448-01-2-4.jpg) and deck checks. Those photographs still do not resolve a VZ749 tab angle or its individual upper marking.

## Geometry budget and validation

The [meshoptimizer guide](https://github.com/zeux/meshoptimizer/blob/master/README.md), [GPUOpen discussion of vertex reuse](https://gpuopen.com/learn/mesh_shaders/mesh_shaders-from_vertex_shader_to_mesh_shader/), [NVIDIA mesh shading discussion](https://developer.nvidia.com/blog/introduction-turing-mesh-shaders/) and [surface simplification with a geometric envelope](https://www.sciencedirect.com/science/article/abs/pii/S0045782505000708) informed the choice of error checks and batching. These compact, permanently attached parts already share the aircraft’s indexed vertex path. There is no separate per-frame allocation, shader, texture fetch, draw call or upload. Each new triangle still costs transforms and rasterization in the colour and shadow passes.

| Version | Vertices | Triangles | Vertex + index bytes |
| --- | ---: | ---: | ---: |
| First integrated hardware | 2,103 | 2,396 | 129,696 |
| Measured reduction | 1,935 | 2,168 | 118,896 |

The final version uses 4 × 1 strips on each low-curvature tab and 2 × 3 on each small doubler. The reduction saves 10,800 bytes (8.3%). There are 92,880 bytes of vertices and 26,016 bytes of indices. These are nominal mesh payloads. Allocator capacity, per-vertex lighting data and actual GPU memory traffic depend on the complete aircraft. The tab’s leading and trailing bevels now have fixed chart widths of 8 and 4 mm independent of taper. Earlier proportional widths made the rendered hinge disappear toward the thin end.

[The CPU test](../../tests/empennage.cpp) checks material and part consistency, winding, finite unit normals, extent and builder state restoration. Its 45 samples per triangle give the following smooth-section margins. [A second test](../../tests/empennage-contact.hpp) projects each facing pair onto its common material chart, clips the hardware triangle against the parent triangle and evaluates separation at all intersection vertices. In this linear chart the height difference is affine and attains a minimum at a vertex. The test accumulates overlap area against hardware area to catch missing support. It uses double arithmetic on the actual float mesh and omits the intentionally tucked bevels. These are chart-wise separations on both control faces and the underside of the body. They are distinct from closest Euclidean distance or a full collision test.

| Top sheet | Smooth section, mm | Tessellated parent, mm |
| --- | ---: | ---: |
| Door leaves | 2.417 | 2.916 |
| Hook recess | 0.276 | 1.385 |
| Port spring tab | 1.013 | 1.035 |
| Starboard trim tab | 1.013 | 1.035 |
| Rudder trim tab | 0.793 | 0.869 |

The CPU test found no degenerate triangles or reversed faces. The projected area matched its support within 10⁻⁷ m² in every reported group. The axle radius stays below 12.01 mm, the closest span margin is 17.50 mm and all moving fittings start at least 320 mm aft of their main hinge. The bill extends to y = −7.027 m and z = −0.500 m. With vectors already reserved, 257 builds on logical CPU 14 of the Ryzen 7 7840HS gave p50/p95/p99 of 269/288/308 µs. This is one-time model construction.

[The GPU check](../../tests/empennage-motion.cpp) exercises the actual [hinge shader](../../shaders/surfaces.glsl) at 33 equally spaced inputs from −1 to +1. It compares all 1,380 moving parent vertices and 420 moving hardware vertices to a double-precision quaternion reference. Worst errors on the RTX 4060 Laptop GPU were 0.415 µm for position and 3.51 × 10⁻⁷ for the normal vector. The smallest sampled elevator-tab distance along x to the analytic hull was 236 mm. The independent elevation ranges of the rudder and elevator fittings remained 138 mm apart. This test checks attachment motion at the vertices and leaves arbitrary triangle collisions outside its scope.

## Marginal cost in Vulkan

The [private comparison](../../tests/empennage-pair.cpp) appends a second index stream in the same allocation. Both draws share all vertices, the fitted model’s baked lighting, shaders, bindings and terrain. One stream omits just these fitting indices. The extra stream exists only in the lab. Streams alternate in ABBA groups. Each group holds simulation time and rotor phase fixed and gives both frame slots equal representation. Shadow and colour stages use existing GPU timestamps, including transitions. Each observation is the mean of the inner two frames minus the mean of the outer two. The matched control repeats the index-buffer offset swap with both streams fully fitted.

RTX 4060 Laptop GPU, Vulkan 1.4 driver, 32 warmup frames and 192 measured frames per run. All times are microseconds. The close camera has both pitch and yaw at +1.

| View and stage | Omitted p50/p95 | Fitted p50/p95 | Paired p05 / p25 / p50 / p75 / p95 |
| --- | ---: | ---: | ---: |
| 960 × 540 shadow | 63.87 / 66.46 | 64.29 / 66.66 | −0.73 / 0.02 / 0.33 / 0.70 / 1.63 |
| 960 × 540 colour | 139.26 / 385.28 | 142.34 / 397.57 | −123.98 / 1.02 / 2.30 / 3.58 / 130.02 |
| 960 × 540 sum | 203.49 / 448.64 | 206.35 / 466.74 | −123.67 / 0.90 / 2.64 / 3.97 / 138.17 |
| 1920 × 1080 chase shadow | 58.88 / 287.84 | 59.34 / 187.07 | −125.67 / −3.20 / 0.16 / 1.93 / 91.41 |
| 1920 × 1080 chase colour | 133.12 / 165.38 | 136.19 / 220.93 | −15.69 / 1.41 / 3.58 / 4.61 / 131.40 |
| 1920 × 1080 chase sum | 192.06 / 437.58 | 195.41 / 419.56 | −424.33 / −16.10 / 3.99 / 15.42 / 189.05 |

Identical-stream paired p05/p50/p95 for the sum were −595.35/−0.80/491.94 µs in the close camera and −122.52/0.57/199.35 µs in chase. An earlier 152/144-frame run gave respective paired medians of +2.46 and +5.91 µs and p95 of +128.81 and +610.96 µs. The direction and size of the central change are consistent with a few microseconds of extra aircraft work. The machine was busy enough that these tails cannot be attributed to the geometry. This experiment excludes static lighting preparation and supplies no independent whole-frame rate claim.

## Reproduction

Run from the repository root. On the shared development machine use the team’s CPU and GPU reservation wrapper around the corresponding commands. The private file derives two instrumented translation units in `.cache/empennage` from the current aircraft builder and inspection camera. Other aircraft changes can affect timings. Terrain in the rendered inspection frames is adapted from © Kartverket under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), see [asset provenance](../../assets/SOURCES.md).

```sh
make BUILD=build-empennage -j2 -f Makefile -f research/empennage/lab.mk \
    build-empennage/empennage build-empennage/empennage-motion \
    build-empennage/empennage-shot build-empennage/wyvern \
    build-empennage/mounts build-empennage/hinges
build-empennage/empennage
build-empennage/wyvern
build-empennage/mounts
build-empennage/hinges
tools/validate build-empennage/empennage-motion

d=.cache/empennage
tool=build-empennage/empennage-shot
python3 -B research/empennage/registration.py > "$d/pose.txt"
python3 -B research/empennage/registration.py port > "$d/port-pose.txt"
python3 -B research/empennage/registration.py port-ring > "$d/port-ring.txt"
tools/validate "$tool" "$d/registered.png" registered < "$d/pose.txt"
tools/validate "$tool" "$d/registered-port.png" portphoto < "$d/port-pose.txt"
tools/validate "$tool" "$d/registered-port-ring.png" portphoto < "$d/port-ring.txt"
tools/validate "$tool" "$d/controls.png" controls 1 192 -4400 9230 950 116 0 -22 31 24 1 0 1 0
tools/validate "$tool" "$d/chase.png" chase 1 192
EMPENNAGE_NULL=1 tools/validate "$tool" "$d/null.png" chase 1 192
```

The other close views are `doors`, `hook`, `link`, `aft` and `rudder`. `NO_TAIL_FITTINGS=1` omits all fittings for a visual comparison without timing. The camera fit uses NumPy and SciPy. For the optional independent measurement, pass the VZ749 formation and both WN334 originals at their stated resolutions to `python3 -B research/empennage/roundels.py VZ749.jpg WN334.jpg WN334-port.jpg`. It also requires Pillow. The images are read only and stay outside version control.
