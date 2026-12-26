# Westland Wyvern S.4 wing fold

The following measurements describe the locked S.4 fittings in v0.1.0. See [the fictional sweep drive](SWEEP.md) for the current extra hardware, motion checks and incremental cost. The inspection commands here use the current build.

This detail is built once in [the wing fold generator](../../engine/fold.cpp) for the spread, locked aircraft in flight. [The aircraft builder](../../engine/wyvern.cpp) calls `fly::wyvern::fold(b)` while constructing the opaque exterior. The call appends both sides to an existing `Builder`, preserves its control fields, and uses the existing paint material. All dimensions below describe the game mesh. The fine hardware is an interpretation, unsuitable as mechanical or maintenance data.

## What should be visible?

The [Admiralty Pilot’s Notes, A.P. 4272C-P.N., January 1955, Part I, pp. 22–23](https://www.scribd.com/document/649634498/Westland-Wyvern-Pilot-s-Manual) describe two wing lights and an additional starboard master light. In flight all three are dark and recessed. A small non-emissive red lens sits in each housing. Exact positions and sizes are estimates. Supporting struts are stowed in flight. The [1955 VZ765 photograph by RuthAS](https://commons.wikimedia.org/wiki/File:Westland_Wyvern_S.4_VZ765_%27181%27_Stretton_25.06.55_edited-2.jpg) shows why the internal moving hardware appears in parked photographs.

Mike Badrocke’s [cutaway, January 1997, items 167, 170 and 171](https://aviadejavu.ru/Images6/AN/AN97-1/34-1.jpg) identifies the front-spar joint, main-spar joint and internal hydraulic jack. The two sets of upper ears and pins have a common hinge line. The lower faces carry low lock fittings. Only the inspection cover, end of the pivot, seal and captive latch of the hydraulic assembly are modelled externally. There is no in-flight fold animation. The [British hardware archive](https://www.aviationancestry.co.uk/blog/?page_id=24) and the [EAA illustrated hardware article](https://www.eaa.org/eaa/aircraft-building/builderresources/while-youre-building/building-articles/basic-construction/aircraft-hardware-what-you-need-to-know) support hexagonal fasteners, folded retaining wires and bearing washers as period construction cues. Exact pin design, jack access, cover shape, lower locks, attachment count and finish remain unverified for VZ749. The model includes no copied source artwork or photographs.

## Where do the joints belong?

The earlier covers had separate local heights, parallel horizontal shafts and centres at y = +0.894 and −0.497 m. The [S.4 plan on Maquettes-Missiles](https://maquettes-missiles.blogspot.com/2017/03/le-westland-wyvern.html) resolves the panel across the fold. On its 1526 × 1201 sheet, the starboard leading and trailing edges cross the joint at about rows 373 and 563. The short bars across the joint lie near rows 397 and 439. That gives about 13% and 35% of local chord, with at least 2–3 pixels of uncertainty from the scan. [The other S.4 plan](https://aviadejavu.ru/Images6/AN/AN97-1/33-2.jpg) also puts the joint at about 40% of semispan. The engine already has a station there at |x| = 2.65 m.

A check on [the 1955 colour photograph of VZ788 at Ford](https://aviadejavu.ru/Images6/MY/MY98-9/13-6.jpg) uses the exposed edge of the outer panel. Along the edge at x ≈ 265–472 px on the 1140 × 522 scan, two candidate fitting groups lie near x ≈ 288–291 and 337–342. Several other attachment points are visible and their functions are uncertain. Projecting the chosen fractions linearly along the edge predicts 290 and 337 px. The old fractions would land around 299 and 403 px. The photo is oblique and shows the folded structure. The comparison only checks spacing, with uncertainty of several pixels and additional perspective error. It cannot certify the shape of the upper faces. No camera-specific corrections or projected textures are used.

| Along the local chord | Front spar | Main spar |
|---|---:|---:|
| Previous stand-ins | 16.20% | 66.81% |
| Joint locations used | 12% | 35% |
| Aircraft-local y | +1.00936 m | +0.37725 m |

The generator takes the secant between the spar positions in the actual loft. Sixteen equal intervals estimate the greatest height of the intervening cambered surface above this line. Lifting the whole secant by that amount plus 5 mm gives a straight axis with room for the joint. Local tangent placement at the two stations would put the bearings on different axes. Each fork carries two lugs, with its partner’s tongue between them. The lips have separate normals on the arc and the end faces. The stepped shoulder, retainer and lower tabs are physical geometry. Inspection at 0.64 m exposed a faceted outline when the nut and bearing washer both had eight sides. Using a hexagonal nut and twelve samples around each washer reduced maximum radial error from 7.61% to 3.41% of washer radius, or 1.45 to 0.65 mm at the larger hinge. This follows directly from `1 − cos(π/n)` for a regular inscribed polygon. Smaller recessed sockets also use hexagons. The changes cost 16 vertices and 24 triangles across the aircraft.

## Why this topology?

[Max’s paper on estimating normals from polygonal facets](https://escholarship.org/content/qt7657d8h3/qt7657d8h3_noSplash_1f8e5eed00bb81a8c89ec419fdc75355.pdf) describes the problem of obtaining smooth shading from irregular triangles. Here the exact generating curves are available. The lug arc uses its analytic normals. Plates follow the same airfoil as the wing, with normals obtained by symmetric differences 0.25 mm each side. Plate-edge normals bisect the cropped corners and meet the crown at the airfoil normal. These choices keep bevel highlights and contour shading independent of triangulation.

[AMD’s explanation of vertex reuse](https://gpuopen.com/learn/mesh_shaders/mesh_shaders-from_vertex_shader_to_mesh_shader/), [meshoptimizer’s indexed-geometry guidance](https://github.com/zeux/meshoptimizer) and [Kapoulkine’s locality study](https://zeux.io/2024/04/09/meshlet-triangle-locality/) favour short runs of adjacent indices. Each profile is a closed strip with one vertex per radial sample per shading ring. No duplicate longitudinal seam, degenerate cap poles, duplicated backfaces or additional draw calls are required. Most fittings are generated once, reflected using their original indices and reversed triangles, then the starboard-only indicator is appended. The geometry lives in the same immutable buffer as the rest of the aircraft. There are no additional textures, per-frame CPU updates, shader branches or descriptor sets for this feature.

## What keeps the parts attached?

The [mesh test](../../tests/fold.cpp) runs the production wing builder first. It computes the height of the actual triangles at each fitting vertex by barycentric interpolation. This includes any discrepancy between the smooth design surface and its tessellation. The pin test recovers face centres from packed alloy vertices, then checks the line through them over 1,999 interior chord positions. Shared indices group triangles into pieces. To establish attachment, the test joins pieces at noncoplanar edge and triangle crossings and traces each component back to the wing. The projected edge signs use scalar triple products in double precision. See also [Woop, Benthin and Wald on edge tests](https://jcgt.org/published/0002/01/05/). This check can reject coplanar contact and does not establish a watertight solid.

| Measurement on the integrated wing with moving controls | Result |
|---|---:|
| Unattached indexed pieces | 0 of 130 |
| Reversed or degenerate triangles | 0 of 3,000 |
| Minimum vertical axis clearance | 5.257 mm |
| Largest bearing centre residual after float packing | 0.0079 µm |
| Highest upper projection from the skin | 50.624 mm |
| Largest underside projection | 11.197 mm |
| Shallowest plate skirt penetration | 1.863 mm |
| Least wire rim setback from exposed head planes | 1.411 mm |
| Least recess from bezel to lens | 2.800 mm |
| Least gap to the inner wing walk and legend | 4.391 mm |

The first integrated inspection exposed a conflict between the hydraulic access cover and the inboard service legend. The access cover now shares the centreline of the removable bay at |x| = 2.243 m and sits aft of it. The indicators fit between the walkway and the doubler at |x| = 2.524 m. A triangle interval test reserves the full stripe and legend width on both sides. The wire end test checks 32 rim vertices against the convex side and end planes of the four nuts. The same geometry also passed AddressSanitizer and UndefinedBehaviorSanitizer.

## Cost and reproducibility

The optional [comparison harness](measure.cpp) builds two immutable aircraft through the same renderer. The reference reproduces the retired covers only in this test executable. The `control` mode draws two separate copies of the updated geometry to reveal timing variation. No comparison switch ships with the game.

| Both wings | Previous covers | Current fittings | Change |
|---|---:|---:|---:|
| Vertices at 48 bytes each | 1,048 | 2,087 | +1,039 |
| Indices at 4 bytes each | 4,944 | 9,000 | +4,056 |
| Triangles | 1,648 | 3,000 | +1,352 |
| Device mesh payload | 70,080 B | 136,176 B | +66,096 B |

The current payload consists of 100,176 vertex bytes and 36,000 index bytes. [Aircraft creation](../../engine/aircraft.cpp) uploads the whole aircraft once, with [one staging buffer and one GPU copy](../../engine/gpu.cpp). At upload the extra payload coexists in the host mesh, the staging buffer and device memory. The host vectors were already reserved. The incremental payload per frame is 132,192 B for two full passes if each pass reads the whole extra mesh once. Caches, vertex reuse, active attributes and memory alignment affect hardware traffic. This figure counts logical bytes and excludes raster and texture traffic.

On a cache miss the [aircraft lighting precomputation](../../engine/aircraftlight.cpp) also builds temporary acceleration structures. An instrumented CPU construction on the 107,329-vertex aircraft measured 148,222 usable triangles with covers and 149,798 with fittings. That count excludes the old degenerate poles. The hierarchy grew from 11,574,208 to 11,698,640 B and sample scratch from 9,486,208 to 9,587,072 B, a combined 225,296 B increase during the bake. A valid cached bake instead carries one packed word per vertex, a payload increase of 4,156 B. The lighting data occupies an existing vertex channel at run time.

Timing uses a Ryzen 7 7840HS pinned to logical CPU 14, GCC at `-O3 -ffp-contract=off`, and the GeForce RTX 4060 Laptop GPU on a busy machine. Construction uses 257 repetitions in reserved vectors. GPU measurements use [Vulkan timestamp queries](https://docs.vulkan.org/samples/latest/samples/api/timestamp_queries/README.html) from [the engine frame timer](../../engine/frames.cpp) on one queue, excluding the initial scene and marking the end of each depth clear, shadow pass and aircraft draw. Each submission alternates ABBA or BAAB with paired rotor phases and the same camera. Each view has 40 warmups then 1,024 samples per variant at 1920 × 1080 with temporal accumulation disabled. Values below are empirical quantiles in microseconds. The timestamps measure complete aircraft passes, with quantization near 1.024 µs and possible pipeline overlap.

| Stage | Covers p50 / p95 / p99 | Fittings p50 / p95 / p99 |
|---|---:|---:|
| CPU mesh generation | 96.381 / 104.627 / 179.117 | 25.017 / 34.926 / 74.110 |
| Chase shadow | 38.912 / 39.936 / 39.936 | 38.912 / 39.936 / 39.936 |
| Chase draw | 100.352 / 102.400 / 133.120 | 100.352 / 102.400 / 107.520 |
| Port shadow | 40.960 / 44.032 / 48.128 | 41.984 / 44.032 / 47.104 |
| Port draw | 358.400 / 376.832 / 402.432 | 358.400 / 379.904 / 399.360 |
| Fold shadow | 41.984 / 45.056 / 191.488 | 41.984 / 46.080 / 249.856 |
| Fold draw | 446.464 / 475.136 / 606.208 | 447.488 / 474.112 / 645.120 |

| Paired shadow plus draw change | Fittings minus covers p01 / p50 / p95 / p99 | Identical control p01 / p50 / p95 / p99 |
|---|---:|---:|
| Chase | −37.888 / 0.000 / 2.048 / 32.768 | −34.816 / 0.000 / 2.048 / 40.960 |
| Port | −39.936 / 1.024 / 24.576 / 43.008 | −56.320 / 0.000 / 27.648 / 46.080 |
| Fold | −256.000 / 1.024 / 38.912 / 254.976 | −259.072 / 0.000 / 41.984 / 808.960 |

The median paired difference is at most one observed timestamp step. Tail variation is material, particularly around the fold close-up. The identical harness also has large positive and negative tails. These observations cannot establish an isolated worst-case cost, a guaranteed frame rate or stable sub-microsecond accuracy. The CPU timings exclude aircraft assembly, uploads and lighting precomputation.

## Run locally

The CPU test is also part of `make check`. The timing and inspection target uses a separate make fragment. On this shared development machine the reservation wrapper serializes GPU work. Elsewhere omit that wrapper and choose a suitable logical CPU.

```sh
mkdir -p .cache/fold
.cache/reserved make BUILD=build-fold -s -j2 -f Makefile -f research/fold/lab.mk \
    build-fold/fold build-fold/wyvern build-fold/fold-gpu
.cache/reserved taskset -c 14 build-fold/fold
.cache/reserved taskset -c 14 build-fold/wyvern
.cache/reserved taskset -c 14 build-fold/fold-gpu
.cache/reserved taskset -c 14 build-fold/fold-gpu control
.cache/reserved tools/validate build-fold/fold-gpu fittings .cache/fold/locked
.cache/reserved build-fold/fold-gpu covers .cache/fold/covers
```

The two inspection commands produce matching native renders with suffixes `-fittings`, `-pivot`, `-locks`, `-starboard` and `-port`. The wing is fixed in aircraft coordinates throughout. These are engineering inspection views. The close camera exposes simplifications in small socket and retainer silhouettes. The photographs available here do not resolve exact lug cross sections or a transmitted lens colour, so further dimensional refinement needs another physical source. The renders contain terrain adapted from [© Kartverket, CC BY 4.0](../../assets/SOURCES.md).
