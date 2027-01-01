# Gravel extraction in Olden

The large pale area east of the lakeside road near Sandnes lies inside
the mapped extraction site. [NGU and DMF records at Knuseverk](https://knuseverk.no/anlegg/stryn/sandnes)
identify a gravel pit in a debris fan with angular, poorly sorted material.
The register lists it as closed in 2026. The game uses an earlier summer.
At 338 of 820 sampled centres in the Sandnes face, late July 2018 NDVI
was below 0.16. Those observations averaged linear RGB (0.158, 0.147,
0.123). Bright mineral, exposed rock, pale snow and a harvested field can
look similar at a distance. The extraction boundary supplies crucial context.

## Survey

Adapted N50 Kartdata and terrain data © Kartverket
([terms](https://kartverket.no/en/api-and-data/terms-of-use),
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)).
Contains modified Copernicus Sentinel data 2018 and 2022. The [meadow notes](README.md)
give the Sentinel scenes, licence, Stryn archive and common build commands.
The same Stryn SOSI archive supplies compound `Steinbrudd` faces and
`Veglenke` centre lines of type `enkelBilveg`. We sampled
[Kartverket terrain](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer)
on 1 January 2027 at 0.5 m pitch in ETRS89 / UTM 32N. Four windows cover
five extraction polygons overlapping the rendered land survey.
[quarries.py](quarries.py) contains exact raster requests and SHA-256
checks of the decoded elevations. It also checks tie points, scale and CRS.
The southwest sample centres and window sizes below are in metres.

| Window | East | North | Width × height |
| --- | ---: | ---: | ---: |
| West | 374900 | 6858650 | 400 × 600 |
| Shore | 385600 | 6850500 | 300 × 350 |
| North | 384800 | 6856350 | 450 × 600 |
| Sandnes | 385300 | 6852550 | 700 × 700 |

1. [Co-register surface heights and optical observations](recovery.md).
   Resolve mineral coverage within each polygon and route returning grass
   to the vegetation material. Reject forested slopes inside the outlines. Reduce
   the influence of mixed boundary colours toward the median of clear
   mineral samples. Keep shaded margins uncertain.
2. Smooth the half-metre DTM before estimating terrain gradients. Measure
   fine vertical scatter separately. The [LiDAR road mapping study](https://www.mdpi.com/2072-4292/2/4/1120)
   illustrates the usefulness of slope in steep terrain. [HRM-Net](https://www.mdpi.com/2072-4292/18/9/1264)
   discusses variable road widths and the spectral similarity between mining
   roads and their surroundings. The 10 m spectral measurements cannot
   resolve individual tyre tracks. We infer plausible routes using the DTM.
3. On a 1 m lattice, identify connected benches with low vegetation, slope
   below 0.19 and vertical residual RMS below 65 mm. Keep a buffer along the
   mapped road. Begin near its most accessible entrance. A shortest-path
   graph carries 16 incoming headings per metre centre. Changing direction
   costs extra and is limited to one sector per 2–2.8 m step. Grow branches
   toward distant unserved work surfaces, penalising excessive detours,
   tight clearance and steep or uneven ground. Smooth each path while
   checking the available space. This produces 19 candidate routes totalling about 1.53 km.
   Six cover approximately 596 m inside Sandnes.
4. An [autonomous loader study](https://www.mdpi.com/2673-4052/6/3/31)
   relates the path to the approach direction and pile shape. Estimate
   single legs departing the haul network on a circular arc with radius
   7, 13, 22 or 31 m followed by a tangent run. Reward rising ground ahead
   of the bucket or a spacious staging area. Require 1.7 m of lateral
   space and over 6 m from the rasterised public road along the leg. Count
   plausible passes to estimate the disturbed area. Keep 62 distinct
   traces totalling 1,205 m including 21 at Sandnes. Suppress impressions
   at crossings. The [inference](handling.py) has no record of actual
   activity or of where vehicles parked.
5. [Bench-line extraction from UAV lidar](https://www.mdpi.com/2076-3417/16/16/7921)
   uses normal variation and curvature as geometric cues. The available
   DTM already describes much of the structure. Differentiate after light
   Gaussian smoothing (σ 0.4 m) on the original grid, before resampling.
   Keep the signed unit normal components, fine vertical scatter and
   low bluffs and hollows relative to local grades. This recovers the
   uneven berm across the lower yard and the edges of several stockpiles.

## Materials and filtering

In the [meadow atlas](README.md) each 160 m square has an index in B
selecting a 10 m page of premultiplied measured reflectance and mineral
coverage, plus the total disturbed area. It also selects a 4 × 4
subdirectory covering the same area. Occupied 40 m squares have three charts.

* A 16 × 16 core and one-texel border in the unused alpha of the page
  directory hold the mineral fraction at 2.5 m. Its integral at 10 m
  agrees with the primary survey within one quantisation step.

* A 16 × 16 core and two-texel border store a premultiplied vector to
  the nearest work route, pad and route support, and relief. Sample it
  at 2.5–5 m spacing. Take the vector length after filtering to resolve
  individual wheel lines. Limit lateral wander to features larger than
  the grain. An earlier version showed sharp transverse kinks because
  cracks in the stone texture could shift a vehicle.
* A 22 × 22 core and single border store the measured surface normal
  and signed offset to the nearest loading pass. The last channel holds
  fine scatter or pass confidence. Fade this chart between 0.67 and 2.6 m
  pixel footprints. Retain the underlying grade where the two disagree
  strongly, as near a road cut. Mirrors omit this chart and fine chips.

The [shader](../../shaders/quarry.glsl) exposes angular gravel in rough
areas and warmer fines on repeatedly disturbed surfaces. Dark wheel
impressions vary with wear and local hollows. Add projected pixel variance
to the squared width of each wheel line. Fade the traces under the
rendered road, houses and driveways. The engine lights the surface at
render time. These charts change neither terrain displacement nor
collision. Geometry and cast shadows remain separate.

The [page audit](check.py) exercises every sampled mip level of all four
charts. It finds 29 colour pages, 178 sets of details and 1,244 exactly
matching joins. Effective bare area is 134,798, 134,796 and 134,803 m²
at the 2.5, 10 and 20 m levels. Eight blank rows keep at least one texel clear
for bilinear filtering along the original lidar boundary at every mip.
The EFM2 file grows by 215,231 bytes over EFM1.
The GPU texture size stays the same. Relative to the original pit
shader this adds a subdirectory fetch below a 12 m pixel footprint
and a normal chart fetch below 2.6 m, only within gravel coverage.

## Visual checks

* In [World Imagery at Sandnes](https://services.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/17/36721/68022)
  (© Esri, Vantor, Earthstar Geographics and the GIS User Community),
  inspect (300,45), 355 × 354 in a 3 × 3 tile window centred there.
  Stockpiles interrupt a broad exposed surface. Survey dates differ.
* [Vestsiden](https://www.myrvang.no/produksjonssteder/vestsiden-pukkverk),
  (15,140), 506 × 260, shows a distinct upper break with regrowth at
  the margins. In [Moss](https://www.skolt-pukk.no/vare-pukkverk-og-miljoparker/moss-pukkverk/),
  (45,426), 800 × 445, warm overlapping tracks contrast with blue-grey
  heaps. In [Svene](https://www.laagendalsposten.no/vis/annonse/svene-pukkverk/),
  (440,272), 704 × 462, curved graded approaches pass asymmetric piles
  and a shadowed edge. These are larger active Norwegian sites.
* In [Ryan Adams' Oklahoma drone footage](https://commons.wikimedia.org/wiki/File:Sand_Silica_Mineral_Strip_Mining_Oklahoma_Drone_Footage_2.webm)
  (3 May 2023, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)),
  (960,738), 680 × 342 at 0.1, 0.7 and 1.5 s, the wheel marks form
  groups broken by crossings. The reddish sand differs from Sandnes.
  These comparisons supplied visual cues only. The game lacks operating
  machinery, overlapping tread relief and individual bucket cuts.

### Recreate the checks

Use the [survey build](README.md) and the terrain grades covering the
four windows above. The new grades use `olden.crag.zst` with SHA-256
`5caf1515be99c6d0f1cfa24b107836441b78ce3284c9bd547be367a0545a43af`.
The historical measurements precede EFM2 and the separate fine-grade
shadow work. See the [EFM2 comparison and checks](recovery.md).

```sh
make -s -j2 build/look
tools/validate build/look .cache/lowland/sandnes.png 6834.83131 5677.19712 642.43768 -9.84566 -15.65442 -2.56694 193.1 51.4 5.74508 940 168 9.35 553 assets/olden.efh
tools/validate build/look .cache/lowland/yard.png 6050 7890 215 90 -28 0 193.1 51.4 38 1920 168 9.35 1080 assets/olden.efh
tools/validate build/look .cache/lowland/pile.png 6358 7920 37.5 31 -21 0 193.1 51.4 51 1920 168 9.35 1080 assets/olden.efh
python3 research/lowland/check.py .cache/lowland/current.png .cache/lowland/sandnes.png
```

Compare the native yard crop at (395,320), 1130 × 568, and close pile
crop at (440,310), 1040 × 570. In the 940 × 553 telephoto view, check
the bank at (287,125), 188 × 58, and apron at (255,276), 183 × 42.
The following figures use display luma 0.213 R + 0.715 G + 0.072 B.
The fraction above code 205 measures bright outliers only.

| Survey and material | Bank p95 | Bank > 205 | Apron p95 | Apron > 205 |
| --- | ---: | ---: | ---: | ---: |
| 56196c0 | 220.7 | 14.86% | 224.3 | 23.03% |
| 118a3ce | 220.6 | 14.67% | 223.8 | 22.91% |
| New grades, no pit material | 215.8 | 11.43% | 205.8 | 5.20% |
| First pit material | 182.9 | 0.03% | 173.7 | 0.00% |
| Paired 40 m charts | 177.2 | 0.00% | 172.5 | 0.00% |

For the last two rows the apron standard deviation changes from 12.0 to
13.3 codes. The broad pad remains light. The bank retains an angular lip
and talus with fewer near-white speckles. On the [route 7 check](README.md),
27 of 2,073,600 pixels changed relative to the build without pit material,
by at most four codes. The lidar GPU check still passed, as did the
single-texel fallback. None of the four mip levels in the meadow pages
changed.

To isolate shape retention, compare the 2.5 m [subfacet](../../shaders/subfacet.glsl)
gradient with the packed chart including the normal agreement blend.
Use half-metre DTM gradients after σ 0.4 m smoothing as the reference.
Take mapped metre cells over 5 m from the road with the vegetation
index below 0.35 and canopy below 0.28. Test each cell's four half-metre
samples with full mineral coverage and full spline weight. At 54,170
Sandnes samples the median and p95 angular errors fall from 4.70° and
20.17° to 1.88° and 9.72°. At 52,890 northern samples the p95 falls
from 17.43° to 8.10°. This tests retention of the source measurements
before grit, occlusion and viewing-distance fades. It cannot establish
the accuracy of the survey itself.

### Motion and cost

At 1920 × 1080 move from (6306,7957,72) by (42,11,4) m/s at 24 Hz, yaw
85°, pitch −43°, vertical field of view 49°, using the lighting above.
Across 24 frames, track 400 Shi–Tomasi corners per adjacent pair in the
1220 × 560 region at (350,260) using 23 × 23 pyramidal Lucas–Kanade
windows. All 9,200 returned within 0.75 pixels. The p95 round trip fell
from 0.014 to 0.010 pixels. The p95 absolute change in tracked 3 × 3
greyscale means was 3.11 codes in both versions. This check favours
textured features. It misses some edges and sky.

Two runs per build on a shared Radeon 780M used six warmup frames and 36
timed frames per run in order A, B, B, A. With the earlier pit charts
the median land GPU time was 4.81 and 4.86 ms. With the new pair it was
4.75 and 4.47 ms. Whole-frame medians including readback were 9.08 and
9.16 ms, then 8.89 and 8.55 ms respectively. Run-to-run variation rules
out a reliable speedup claim. Median warm file read and decompression
for the meadow atlas alone took 2.86 ms without gravel, 3.26 ms with
the initial gravel charts and 3.49 ms with the new pair. This used 30
rotated trials per build after four warmups.
