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
Contains modified Copernicus Sentinel data 2018. The [meadow notes](README.md)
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

1. Compute soft mineral coverage from three dates of NDVI, measured
   near-infrared reflectance and canopy. Reject leafy ground and heavily
   wooded slopes, including enclaves within the mapped outlines. Reduce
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
   checking the available space. This produces 17 candidate routes totalling
   about 1.45 km. The Sandnes candidates have median grade 5.3% and p95
   13.8%. Their nearest approach to the rasterised public centre line is 7 m.
4. In the [existing atlas](README.md), B of a 256² directory selects a pair
   of pages per 160 m square. The 10 m page stores premultiplied measured
   reflectance and coverage. The 2.5 m page carries a premultiplied vector
   to the nearest work route, pad and route support, and local relief.
   Preserve shallow hollows on graded ground and the coarser shapes of
   stockpiles. Suppress individual wheel marks at junctions. Detail beyond
   the maximum filter reach is omitted. No extra texture or GPU memory is
   needed. The compressed file grows by 143,929 bytes.

The [page audit](check.py) exercises all sampled mip levels of both
charts. It finds 29 paired pages, 170 exactly matching joins and empty
colour support against missing neighbours. Effective bare area changes
from 123,834 to 123,835 m² between the 10 and 20 m levels. The first
eight atlas rows stay blank. This keeps at least one texel clear for
bilinear filtering along the original lidar boundary at every mip.
