# Which ledge carries the tree?

In the 1,120 × 700 view below, the crop starting at (329, 220), size
366 × 322, has individual dark crowns scattered over pale rock in
`56196c0` and `118a3ce`. More detailed terrain in `a0a788a` makes the
problem easier to see. Tagging the visible crowns in that version and
reading their uncurved world positions gave 2,200 pixels from 1,088
distinct stems. All stood inside the fine survey. The horizontal cliff
displacement was zero at all those roots. Forest cells already pin the
four host controls. Instead, 243 stems occupied individual 2.5 m facets
steeper than 60°, and relative to the active mesh 167 bases floated over
1 m above ground and 94 were buried over 1 m.

## What survives on real cliffs

I compared unscaled windows from Szilas's
[Geiranger cliff](https://commons.wikimedia.org/wiki/File:Geiranger_fjord,_face_in_the_vertical_cliffs.jpg)
(1700, 1360, 700 × 460) and Simo Räsänen's
[Oldedalen from Hoven](https://commons.wikimedia.org/wiki/File:Oldedalen_from_Hoven,_Stryn,_Vestland,_Norway,_2025_May.jpg)
(850, 760, 700 × 428). Crowns follow shelves in broken bands. Some stand
alone on small steps. The [fjord panorama](https://commons.wikimedia.org/wiki/File:Geirangerfjorden.webmhd.webm)
at 16.4–17.9 s, left 366 × 322 pixels from y = 126, shows the continuity
of a wooded shoulder and a sharp break to rock as the camera moves.
These are visual comparisons across similar terrain, with different
season, scale and light. None of the pictures feed the engine.

The [regional inventory](https://world-heritage-datasheets.unep-wcmc.org/datasheet/output/site/west-norwegian-fjords-geirangerfjord-and-naeroyfjord/)
describes the importance of exposure, soil and moisture. Even spruce can
[root in cracks](https://www.sciencedirect.com/science/article/pii/S0341816218304454).
Small laser-derived triangles give noisy inclinations
([Næsset §2.4.4](https://www.mdpi.com/2072-4292/7/4/4702)), and
[a downslope crown maximum can be offset from its stem](https://ris.utwente.nl/ws/portalfiles/portal/276844073/Effect_of_slope_on_treetop_detection_using_a_LiDAR_Canopy_Height_Model.pdf).
Keep all measured and planted positions. Apply the extra support test
only where the engine regenerates a stand from coarser evidence.

## Regenerated stands

The [SIGGRAPH Asia 2026 ecosystem model](https://doi.org/10.1145/3842499)
separates individuals and aggregate populations. Here the aggregate is
the existing 10 m canopy and optical survey. We check individual origins
against the finer terrain while streaming pages, without simulating growth
or changing the measured population. The inputs and licences are
[already in the game](../../../assets/SOURCES.md), including the Norwegian
Mapping Authority terrain and the Copernicus vegetation signal.

Test roots in cells with centre gradient ≥0.6 or a mixed corner difference
of at least 6 m. Use the actual SW–NE support triangle, with host heights
in gaps. Give its squared gradient 75% of the vote and the surrounding
cell 25%. Both the vote and the local gradient must pass. For a 7 m tree
the permitted slope ranges from about 43° to 65°, depending on vegetation
index, cover and brightness. Shorter trees get a little more room. These
are fitted priors. Keep the existing spacing, roof, road and water tests.

For calibration, regenerate the Olden 4,096 m square with the
[measured rows](../../crowns/README.md) withheld. Compare cells of
centre gradient (1, 1.75] in the same footprint. Gross area sums πr²
before overlap. The steep columns use the local 2.5 m triangle.

| Sample | Stems | Gross m² | >60° | >70° |
|---|---:|---:|---:|---:|
| Measured | 80,253 | 1,264,443 | 8,066 | 192 |
| Generated before | 91,947 | 1,403,627 | 18,136 | 2,709 |
| Generated now | 82,978 | 1,264,922 | 9,528 | 44 |

This comparison guided the fit. There is still an excess on 60–70°
ground and too few on the steepest slopes. The full two-island run
retains 55,992,102 of 56,424,331 stems (99.23%), including all 552,391
measured trees. In the marked cliff crop, 402 of 1,088 original stems
remain, 12 of them over 60°. Their median vegetation-index code rises
from 10 to 12. The green shelf still carries a grove.

## Following a changing surface

* Decode one shared 5 × 5 grade stencil per occupied cell. Store the
  interpolated fine triangle height in the existing 1/16 m vertical code.
  At close range the mesh uses the erosion evaluator. In gaps and blends
  its impostor follows the same rolling ground cache, tapering to the
  packed surface from 236 to 300 m.
* In each 8-byte record the two 1/512 m horizontal offsets have constant
  midpoint bits. Recover them before any location or seed calculation.
  Both clear means incomplete grade. Both set means zero correction.
  A lone low or high bit adds +0.625 or −0.625 m at 5 m pitch. Predict
  that surface as ¾ fine plus ¼ coarse and encode the remaining error
  for broken terrain and explicit placements. On the surviving cliff
  sample this reduces the 5 m p95 error from 0.645 to 0.292 m.
* [Terrain clipmaps](https://developer.nvidia.com/gpugems/gpugems2/part-i-geometric-complexity/chapter-2-terrain-rendering-using-gpu-based-geometry)
  blend neighbouring resolutions. This engine moves odd vertices towards
  the lower even neighbour. Track that motion with one local collapse
  fraction using the actual selected density and clearance. At 10 m
  pitch a single gather reconstructs the triangle. On coarser meshes
  invert the unequal split and read the three corner heights. At
  intermediate finer pitches use the packed predictor. This avoids
  decoding three compressed survey patches for every billboard vertex.
  A shared 64 m limit bounds the displacement in both page culling and
  the shader. At 40 m pitch a 32 m limit left eight of 12,935 Fjord
  stems over 1 m off the surface. The 64 m limit left none.
* The near stand shadow uses the same root correction as the close mesh.
  The larger grove shadow keeps the persistent root so camera movement
  does not alter the light projection. It can diverge from a morphed
  billboard or the synthetic detail on an incompletely surveyed slope.

## Reproduce

From the project root, with the regular game assets available, run

```sh
make -f Makefile -f research/forest/rooting/lab.mk -f research/erosion/lab.mk \
    build/forest-contact build/erosion-facet build/crowns-pages build/forest-pages build/look build/fly
build/crowns-pages full
build/forest-pages
tools/validate build/erosion-facet
tools/validate build/forest-contact
build/look far.png 2893.92943 -16371.37191 608.93819 47.71912 9.41393 0 193.1 51.4 41 1120 168 9.35 700 assets/fjord.efh
build/look ledge.png 4100 -15088 812 86.8 -4 0 193.1 51.4 24 1120 168 9.35 700 assets/fjord.efh
build/fly --route 2 --mount chase --start 5 --single --capture geir.png --size 1920x1080
```

In the far crop the 402 surviving stems had 74 vertical errors above
1 m at the active detail level. They now have zero, with absolute p95
falling from 1.939 to 0.049 m. Compare the closer crop (598, 218,
440 × 354) for the exposed trunks at the left wall and the retained
trees on grass. The 1080p game crop (1250, 90, 382 × 336) also shows
the changes to cliff geometry and shading since `118a3ce`. Use the
`a0a788a` comparison to isolate forest placement.

The optional [GPU test](contact.comp) sweeps **all**
12,935 roots in the Fjord plots and 3,488 in Olden, including hidden
stems. It reconstructs the triangle with `patchFacet` and each vertex's
own morph, and compares old bilinear and new persistent support on the
same surviving roots. These dry plots omit lake guards and the rolling
close cache. The test measures geometric contact before rasterization.

| Pitch or transition | Fjord p95, m before → after | Olden p95, m before → after |
|---|---:|---:|
| 2.5 m | 1.575 → .030 | 1.015 → .562 |
| 5 m | 1.320 → .280 | .870 → .471 |
| 5 to 10 m, halfway | .962 → .514 | .632 → .412 |
| 10 m | .508 → .001 | .331 → .001 |
| 10 to 20 m, halfway | 1.829 → .040 | .930 → .022 |
| 20 m | 3.235 → .001 | 1.617 → .001 |
| 20 to 40 m, halfway | 4.863 → .132 | 2.987 → .071 |
| 40 m | 8.268 → .001 | 3.911 → .001 |

The table uses lateral motion. Approaching directly from above gave
.526 m and .415 m at the difficult 5–10 m midpoint. Only 1,727 Olden
stems fall on fully surveyed triangles. There the 2.5 m p95 is .029 m.
Synthetic erosion farther than the cache can still leave visible gaps.
The test divides the greater of horizontal range and altitude clearance
by the split distance for a 10 m terrain interval. It samples this ratio
at ±.00001 around each transition. The maximum change in root height
was .00012 m. This measures continuity separately from fit. At the
5–10 m midpoint, 90 Fjord roots and 29 Olden roots still differed by
more than 1 m in the lateral sweep.

The sweep exposed a separate error on exact diagonals. In
[`patch_facet.glsl`](../../../shaders/patch_facet.glsl) a fused
multiply-subtract could make both opposite orientations positive.
Folding the block then skipped the containing face. Round both products
the same way and use the eye-relative corners from the raster pass.
The [independent containment test](../../../tests/erosion_facet.cpp)
adds 8,192 diagonal probes to each of four sets of 131,072. On Radeon
780M the old code missed 978 faces by up to 79.94 m. All 557,056 probes
now pass with maximum exterior distance 2.32 µm.

## Cost and motion

The rolling CPU root cache grows by 384 KiB. Eight-byte streamed trees,
assets and GPU image storage are unchanged. The forest pass reads two
existing height samplers and uses 16 more push-constant bytes.
On two pinned CPU threads, loading the initial disk and copying to host
memory took 91 → 162 ms near (4100, −15000) in Fjord and 43 → 116 ms
near (5376, 3400) in Olden. Cold starts and large cuts pay this cost.
Moving north by 8 m per 5 ms frame for 360 frames in each region gave
no worker waits in motion. Foreground page update p95 was .430 → .339 ms
and .269 → .284 ms respectively. The 4.53 km serial page-generation
benchmarks, median of five warm runs, took 70 → 119 and 39 → 74 ms.

Render 24 frames at 24 Hz after six warm-up frames. Measure GPU forest
timestamps on Radeon 780M and track the central 576 × 352 crop with
17 × 17 Lucas–Kanade windows, rejecting round trips above .25 pixel.
The last column reports p95 mean absolute luma error inside the tracked
windows in 8-bit codes. It includes wind, parallax and disocclusion.

| Pass from `a0a788a` to candidate | Median GPU forest ms | Tracked p95 |
|---|---:|---:|
| Far pose above, velocity (55, 26, 2) m/s | .668 → .732 | 4.149 → 4.059 |
| Near (4030, −15090, 703), (27, 36, 12) | .604 → .638 | 7.960 → 7.917 |
| Dense Olden (4840, 3980, 900), (8, 33, −1) | 3.899 → 3.840 | 3.750 → 3.744 |

Near heading, pitch and vertical field of view were 86°, −6°, 40°.
Olden used −11°, −14°, 31° at 1920 × 1080. The differences are small
relative to run variability. These short captures test for a new visible
discontinuity and bound the cost in those views.
