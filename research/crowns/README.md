# Oldedalen canopy envelopes

The game needs stable positions and dimensions of visible crowns over a steep
4,096 × 4,096 m swath. An aerial surface records the tops of the canopy. It
can hide suppressed trees, merge adjacent crowns, and report houses, water
artifacts and cliffs as vegetation. An envelope represents one part of that
visible surface. Stem locations, species, and understory are uncertain.

## What the measurements support

The inputs are the [Kartverket terrain and surface survey](../../assets/SOURCES.md)
resampled by the project to 1 m pixels in ETRS89 UTM 32N. Offset pixel centres
by 0.5 m from the lower left E382000 N6846000. The game places this at
(+2800,+1000) m relative to Olden. Relative height is surface minus terrain.
The input loader maps nonpositive heights and heights ≥45 m to zero.

On the first inspection of the four adjacent pairs of grids, omitting a
two-pixel outer band to measure slope, 7,144,722 samples rose over 2 m.
357,756 of them had zero quantized NDVI. Of samples ≥2 m, 446,024 had
a four-metre centred terrain grade of 2.2 or steeper. Treating every
positive height as a tree would populate open water and near-vertical rock.

The key evidence used to choose the representation and tests is below.

* [Pitkänen et al., adaptive estimation from a canopy height model](https://www.isprs.org/proceedings/XXXVI/8-W2/PITKAENEN.pdf)
  compared smoothing, elimination by predicted diameter, and Laplacian
  filtering against Finnish plots. Their local diameter prior is
  `1.20 + 0.16 × height` in metres. Only a small fraction of suppressed
  trees appear as peaks. Use this model to set scale, then infer a
  projected area separately for each crown.
* [Khosravipour et al., effects of slope on treetop detection](https://doi.org/10.1016/j.isprsjprs.2015.02.013)
  explain how subtracting a sloping terrain from a broad treetop first
  can displace apparent peaks downhill. Evaluate the top on absolute
  elevations, using terrain under the inferred centre for its height.
* [Ramtvedt et al., measurements of small spruce trees in southern Norway](https://www.mdpi.com/2072-4292/14/6/1482)
  report mean height 4.31 m and east-west crown width 2.12 m for 15
  specimens. [Sharma et al., measured crown dimensions](https://www.mdpi.com/1999-4907/9/9/555)
  report mean height 16.9 m and crown diameter 3.7 m for Norway spruce in
  a different region. Both are scale checks. Mixed species, competition,
  age and canopy overlap preclude a universal height-to-radius ratio.
* [Recent gradient-driven crown expansion](https://www.mdpi.com/2072-4292/17/2/196)
  and [the adaptive crown-shaped method](https://www.mdpi.com/2072-4292/16/5/825)
  motivate checking crown support at more than one distance from a peak.
  [The 2026 transformer study](https://www.mdpi.com/2072-4292/18/11/1674)
  reports transfer across a wide range of forest densities. Oldedalen
  has no colocated field labels. The test here asks how well the small
  renderer record preserves the measured canopy surface.

* [Weligepolage et al., conifer canopy shape](https://ris.utwente.nl/ws/portalfiles/portal/306760999/1_s2.0_S0303243411001292_main.pdf)
  compared airborne and terrestrial surfaces and found cone and paraboloid
  profiles plausible for the upper crown. Test both profiles. Airborne
  samples can miss a pointed tip.

## From 1 m pixels to 6 bytes

The detector in [detect.cpp](detect.cpp) runs offline on 256 m squares
surrounded by a 32 m halo. The [export](../../tools/lidar) already uses
bilinear reconstruction. A second blur erased many summits. On steep
slopes a lower crown touching a taller neighbour can appear as a shoulder.
The detector keeps candidates with at most four higher neighbours and
scores both local summits and shoulders by elevation differences from
the one- and two-pixel rings. Planar tilt cancels in each difference.
A variable exclusion disk suppresses nearby lower-ranked candidates.
The initial spacing in metres is 0.8 + 0.6 × the sum of the predicted
radii. It grows to at least 1.75 dominant radii when the surface drops
more than 15% of the dominant height.

At least three neighbours must support a putative top in both absolute
and relative height. A planar-patch test rejects broad, smooth roofs. A
damped quadratic offset locates the peak within its source pixel. When a
cone fits a supported summit substantially better than a paraboloid, the
intercept can recover up to 20% additional height. Subtract the bilinear
1 m DTM underneath that estimate. Reject centres below water, outside
3.5–40 m in height, with NDVI below 0.45, above 1,000 m local altitude,
or faster than 1.75 m rise per metre of horizontal run in the centred
4 m gradient. Additional guards suppress tall outliers near the treeline
and reprojected roots over 4 m from the in-game soil. These thresholds
are model choices. Their main cost is low recall on steep cliffs.

Each candidate competes for supported pixels within a height-dependent
distance. The assignment cost is squared horizontal distance in units
of the radius prior plus squared vertical difference in units of
0.6 × height + 1 m. Integrating a smooth transition from 2 to 5 m
gives projected area. Blend 30% of the prior radius and 70% of the
equal-area radius scaled by 1 + 1.3 × the fraction of eight-neighbour
contacts shared with adjacent segments. This compensates for overlapping
branches. Limit the result to 1.8 prior radii and at least 0.55 m.

The 16.78 km² square produces 554,955 envelopes before object exclusions.
Moving both processing axes by 128 m preserved every centre, height and
radius byte for byte. There were no duplicate positions or pairs closer
than 1 m. The fitted roof footprints excluded 798 disks within 0.25 m,
then the packed lane table excluded 1,202 centres within 0.2 m of paths
or 0.5 m of larger roads. Overhanging branches are allowed over lanes.
An independent double-precision check across all exported centres and
120 roofs measured a minimum disk-to-roof gap of 0.25882 m and minimum
centre-to-lane gap of 0.20001 m.

## Validation

[check.cpp](check.cpp) hides 10% of the surface-height pixels before any
detection, where (x + 3y) modulo 10 is 4. Their replacements average the
four retained cardinal neighbours. The DTM and spectral vegetation index
remain available. Development tiles satisfy (column + 3 × row) modulo 5
equal to 0. The comparison below uses separate tiles where this is 2.
Evaluate withheld pixels at least 8 m inside each tile, NDVI ≥0.6, ground
elevation 1–900 m above the local water plane and grade ≤1.5. Detection
precedes road and building exclusions for every method, keeping fitted
roof geometry out of the predictors. Rasterize the quantized disks,
taking the highest supported surface above each test pixel. For normalized
distance s ≤1 the profile height is H × (1 − 0.5s²). A gap predicts zero.

The test has 163,478 pixels including 85,484 with measured height ≥3.5 m.
IoU, precision and recall describe the **surface occupancy at this
threshold**. They cannot establish stem counts. The same survey supplies
neighbouring pixels, so this measures local reconstruction from correlated
measurements. The four-neighbour diagnostic retains 90% of a dense raster
and provides no geometry.

| Reconstruction | IoU | Precision | Recall | MAE m | RMS m | Bias m |
|---|---:|---:|---:|---:|---:|---:|
| Fixed 5×5 height maxima, prior width | .162 | .975 | .163 | 4.320 | 6.283 | −4.235 |
| Smoothed elevation maxima, adaptive radius | .131 | .997 | .131 | 4.464 | 6.498 | −4.457 |
| Same with area assignment | .376 | .980 | .379 | 3.311 | 5.269 | −3.137 |
| Adaptive height maxima, area assignment | .603 | .954 | .621 | 2.435 | 4.087 | −1.837 |
| Summit and shoulder envelopes | .854 | .936 | .907 | 1.337 | 2.262 | −.428 |
| Same envelopes, pointed profile H × (1 − 0.5s) | .834 | .943 | .878 | 1.563 | 2.369 | −.992 |
| Four-neighbour interpolation | .909 | .943 | .962 | .646 | 1.042 | +.004 |

Median absolute error is 0.729 m, p90 3.222 m, p99 8.703 m. MAE rises
from 0.960 m for grade under 0.5 to 1.459 m for 0.5–1 and 1.809 m for
1–1.5. A further 15,123 steep samples above that cutoff yield IoU .490
and MAE 4.661 m. Cliff returns, unresolved vegetation and inaccurate soil
heights remain difficult to distinguish there.

At ground projection the disks cover 54.57% of those test samples.
[Branch mesh](../branches/README.md) silhouette estimates of 66.6%,
74.0% and 76.2% of a disk for spruce, pine and birch would give 42.10%,
45.31% and 46.21% effective vertical cover, respectively, assuming
independent gaps at each overlap. This is a sensitivity calculation.
The fitted height surface, silhouette and canopy light transmission
measure different quantities.

[synthetic.cpp](synthetic.cpp) also tests isolated tops of known radius,
height 6–21 m and subpixel offset over grades 0, 0.5, 1 and 1.4.
Greedy pairing by distance within 1.25 m found all 576 cones and all
576 paraboloids exactly once. Mean horizontal, height and radius errors
were 0.121, 0.813 and 0.200 m on cones and 0.081, 0.063 and 0.168 m on
paraboloids. The remaining cone height bias was −0.812 m. The detector
rejected 576 synthetic spikes, low-NDVI patches and flat roofs. These
controlled checks lack survey noise and crowding.

## Distribution, support and projected scale

| Quantity | p10 | Median | p90 | p99 | Maximum |
|---|---:|---:|---:|---:|---:|
| Height m | 4.33 | 7.83 | 14.50 | 22.83 | 39.83 |
| Radius m | 1.34 | 2.09 | 2.81 | 3.56 | 5.44 |
| Grade | .360 | .679 | 1.197 | 1.692 | 1.750 |
| Crowns per occupied 128 m page | 31 | 761 | 1236 | 1462 | 1699 |
| Absolute 10 m terrain vs 1 m DTM error m | .055 | .323 | 1.213 | 3.076 | 4.000 |
| 2.5 m mesh vs bilinear height gap m | .000 | .003 | .017 | .054 | .632 |
| 5 m mesh gap m | .001 | .011 | .067 | .218 | 2.026 |
| 10 m mesh gap m | .003 | .043 | .266 | .853 | 6.236 |

Terrain against the DTM has bias −0.052 m and RMS 0.792 m. Mesh gaps
are analytic, assuming regular subdivisions with a SW–NE diagonal,
before displacement or morphing. Use the actual soil support for the base
of a tree. The 1 m survey supplies its height above soil. Among 1,163
occupied full hectares, median density is 505, p95 843 and maximum 1,071
envelopes per hectare, centred at local (6550, 3550) m. Mean diameter
is 2.68 m at heights below 5 m and 6.00 m at 15–20 m. These are broader
than the spruce-only field means above. Shared canopy segments, broadleaf
crowns and the overlap allowance all affect width.

[projection.cpp](projection.cpp) projects actual survey records through the
[Olden camera](../../engine/views.hpp), testing apex visibility against
terrain at 5 m intervals. It ignores tree-to-tree occlusion. These
geometric scales inform filtering in [reference crops](../matching/areas.json).
They do not measure photographic agreement.

| Crop start and size in pixels | Visible apexes | Median slant m | Median vertical pixels | Median diameter pixels |
|---|---:|---:|---:|---:|
| Wooded headland (330,374) 284×174 | 29,730 | 3,014 | 2.79 | 1.37 |
| Shadowed crowns (388,399) 116×94 | 5,078 | 2,865 | 2.81 | 1.40 |
| Forest edge (186,492) 202×128 | 8,015 | 2,460 | 3.49 | 1.80 |
| Pasture (168,583) 300×188 | 3,573 | 2,009 | 2.99 | 1.83 |

