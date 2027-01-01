# Oldedalen canopy envelopes

The game needs stable positions and dimensions of visible crowns over a steep
4,096 × 4,096 m swath. An aerial surface records the tops of the canopy. It
can hide suppressed trees, merge adjacent crowns, and report houses, water
artifacts and cliffs as vegetation. An envelope represents one part of that
visible surface. Stem locations, species, and understory are uncertain.

The source observations and the extension inferred from satellite data have different certainty. Only the first set is directly localized by the airborne height survey.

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
or steeper than 1.75 m rise per metre of horizontal run in the centred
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

The 16.78 km² square produces 554,582 envelopes before object exclusions.
Moving both processing axes by 128 m preserved every centre, height and
radius byte for byte. There were no duplicate positions or pairs closer
than 1 m. The fitted roof footprints excluded 798 disks within 0.25 m,
then 8 conflicts with physical landings and 5 more along door approaches.
Roads and paths excluded 1,208 roots. Keep each centre clear by at least
0.2 m on paths or 0.5 m on larger roads, and exclude the flared trunk
from the surface. Overhanging branches are allowed over lanes.

The corrected shoreline excluded 172 more roots. The entire square
enclosing the estimated trunk flare of 0.085 times the crown radius must
be over 1/32 m above the water plane. A bilinear patch attains its minimum
at a corner, so [clearance.hpp](clearance.hpp) tests the corners and all
intersections with terrain cell boundaries. This leaves **552,391 measured
envelopes** in the 3,314,358-byte EFC2 asset. Independent double-precision
checks found minimum gaps of 0.25882 m to 120 roofs and 0.3632 m to 64
landings. Estimated trunk flares clear 120 door approaches by at least
0.5053 m and 441 driveway segments by 0.5593 m. The minimum centre-to-lane
gap is 0.20001 m, leaving at least 0.00111 m beyond the flare on the
quantized road geometry. A separate 16-direction soil check around each
trunk found a minimum elevation of 0.03931 m above water. These estimates
apply to the bilinear terrain and road model. They do not model displaced
mesh or wave motion.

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
| Same with area assignment | .376 | .980 | .379 | 3.311 | 5.268 | −3.136 |
| Adaptive height maxima, area assignment | .603 | .954 | .621 | 2.435 | 4.087 | −1.838 |
| Summit and shoulder envelopes | .854 | .936 | .907 | 1.338 | 2.263 | −.429 |
| Same envelopes, pointed profile H × (1 − 0.5s) | .834 | .943 | .878 | 1.563 | 2.370 | −.993 |
| Four-neighbour interpolation | .909 | .943 | .962 | .646 | 1.042 | +.004 |

Median absolute error is 0.729 m, p90 3.224 m, p99 8.715 m. MAE rises
from 0.962 m for grade under 0.5 to 1.459 m for 0.5–1 and 1.809 m for
1–1.5. A further 15,123 steep samples above that cutoff yield IoU .490
and MAE 4.661 m. Cliff returns, unresolved vegetation and inaccurate soil
heights remain difficult to distinguish there.

At ground projection the disks cover 54.56% of those test samples.
[Branch mesh](../branches/README.md) silhouette estimates of 66.6%,
74.0% and 76.2% of a disk for spruce, pine and birch would give 42.09%,
45.30% and 46.20% effective vertical cover, respectively, assuming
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
| Grade | .361 | .679 | 1.197 | 1.692 | 1.750 |
| Crowns per occupied 128 m page | 29 | 759 | 1236 | 1462 | 1699 |
| Absolute 10 m terrain vs 1 m DTM error m | .055 | .323 | 1.215 | 3.078 | 4.000 |
| 2.5 m mesh vs bilinear height gap m | .000 | .003 | .017 | .054 | .632 |
| 5 m mesh gap m | .001 | .010 | .067 | .218 | 2.026 |
| 10 m mesh gap m | .003 | .043 | .266 | .853 | 6.236 |

Terrain against the DTM has bias −0.052 m and RMS 0.792 m. Mesh gaps
are analytic, assuming regular subdivisions with a SW–NE diagonal,
before displacement or morphing. Use the actual soil support for the base
of a tree. The 1 m survey supplies its height above soil. Among 1,162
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
| Wooded headland (330,374) 284×174 | 29,387 | 3,014 | 2.80 | 1.38 |
| Shadowed crowns (388,399) 116×94 | 5,078 | 2,865 | 2.81 | 1.40 |
| Forest edge (186,492) 202×128 | 7,989 | 2,460 | 3.49 | 1.80 |
| Pasture (168,583) 300×188 | 3,542 | 2,011 | 2.99 | 1.83 |

## Runtime survey access

`fly::readCrowns()` in [crowns.hpp](../../engine/crowns.hpp) returns
page-sorted six-byte records with two uint16 positions, uint8 height and
uint8 radius. Positions are (code + 0.5)/16 m relative to the swath.
Height is code/6 m and radius code/32 m. EFC2 starts with 12 little-endian
bytes containing the magic, row count and CRC32C of the raw payload.
The reader checks the file size and count before allocating the result.
A single unbuffered payload read targets the destination vector.
The [CRC](../../engine/crowns-format.hpp) uses one hardware dependency
chain on SSE4.2 systems, with a portable fallback. See [a comparison of
CRC32C implementations](https://www.corsix.org/content/fast-crc32c-4k).
Its role is accidental damage detection. [The test](../../tests/crowns.cpp)
also checks ordering, occupied ranges, duplicate positions, a known
CRC test vector, cross-implementation agreement and all 102,400 page
queries. GCC with AddressSanitizer and UndefinedBehaviorSanitizer and a
separate Clang build passed. Twelve malformed-file tests passed.

`crownPageId(c)` counts 128 m pages from Olden's local origin with row
stride 320. `crownPage(all, id)` returns a span by binary search. To convert
this ID to the full-island SW-origin page index for generation, add
160 × 321. This conversion is specific to the positive local coordinates
of this swath. Storage and the backing vector stay with the caller.

The following historical timings use the 552,955-row survey preceding
the shoreline and entry adjustments. On a Ryzen 7 7840HS, Linux CPU 14,
GCC C++20 −O3, the offline bake took
2.53 s wall including source decode, test summaries and output. Detection
and obstacle exclusions took 1.58 s. Peak RSS was 254,024 KiB. Read tests
rotate the order of three readers and reconstruct identical rows. Three
warmups precede 99 trials, including allocation, open, read, checksum when
present, scratch cleanup and close. Equality comparison and destruction
of the returned vector occur after measurement. Median of three runs of
each summary statistic, with a warm OS file cache, follows.

| Input | Bytes | CPU median ms | Wall median ms | Wall p95 ms | Wall p99 ms |
|---|---:|---:|---:|---:|---:|
| EFC2 | 3,317,742 | .658 | .666 | .846 | .928 |
| Bare records without checks | 3,317,730 | .368 | .368 | .556 | .650 |
| Delta positions, six byte planes, zstd 6 with checksum | 1,944,546 | 2.879 | 2.907 | 3.973 | 4.651 |

Buffered reads of EFC2 in the same rotating benchmark measured 1.945 ms
median wall. Heap state affects this comparison. With a fixed 16 MiB trim
threshold, both approaches took about 2.6 ms. These timings say little
about cold storage latency. Reading the 1,089 candidate pages in shuffled
order costs about 88 µs per pass by binary search. A caller-owned table of
1,090 uint32 offsets costs about 37 µs once and 0.66 µs per shuffled pass.
This prototype uses the search for isolated pages. A sequential consumer
can walk the sorted records directly.

## Extending the forest from satellite data

The synthetic generator uses only each island's packed 10 m [Survey](../../engine/survey.hpp),
terrain, optional verified road table and optional measured crowns.
[Data-driven authoring of large-scale ecosystems](https://perso.liris.cnrs.fr/apeytavi/website/publication/hal-03007259/)
motivates conditional placement from examples. [Kopf et al.](https://johanneskopf.de/publications/blue_noise/paper/Recursive_Wang_Tiles_For_Real-Time_Blue_Noise.pdf)
demonstrate deterministic access to large tiled point sets. Uniform
blue noise alone loses the correlation of adjacent tree heights.
[Öztireli and Gross](https://cgl.ethz.ch/Downloads/Publications/Papers/2012/Ozt12b/Ozt12b.pdf)
use pair statistics to characterize point distributions. Here the local
checks include neighbour distances and the heights and radii at both
ends of each nearest-neighbour link.

[calibrate.cpp](calibrate.cpp) trains the existing [cover regression](../../tools/crown-fit.hpp)
on Sentinel-2 and the available surface differences. It replaces the
direct laser-derived cover in the surveyed square with the spectral
prediction. The original code's 510 m holdout blocks stay out of both
the regression and donor library. Cover prediction RMSE on 25,505 held
10 m cells is .207 versus .408 for the original NDVI and altitude rule.

[patterns.py](patterns.py) selects 64 measured examples for each nonzero
cover nibble in four altitude bands, divided at 300, 600 and 800 m.
Rare classes borrow the closest cover class at the same elevation band.
A greedy approximation to [feature mean matching](https://proceedings.mlr.press/r8/chen10a.html)
followed by single-example exchanges minimizes discrepancies in counts,
height, projected area, size histograms and within-group variance.
Low harmonics of 10 m position help avoid a visible cell grid.
The unit of selection is a complete measured 10 m group, including
legitimate gaps. The sampling target includes the expected number of
edge conflicts. For a uniform intensity λ, integrating the overlap of a
1.5 m exclusion disk with the left and lower half planes gives a first
order rejected fraction of 4 × 1.5³ × λ / 30. A further 2.9% accounts
for rejected sites and omitted lowest cover. The target within-group
variance is 79% of the training value to offset unrelated marks meeting
across a cell boundary. Both adjustments were tuned on development data.

The [generator](../../engine/crowns-pages.cpp) reads the immutable EFP1
library once. It expands the eight rotations and reflections and records
which points touch each boundary. A smoothly varying field on a 40 m
grid selects the local maturity quantile. The four neighbours 20 m away
supply an additional predictor for mean height at a given cover class.
Terrain grade, altitude and NDVI limit placement. Near a shoreline, test
the entire trunk footprint under each proposed root, rounded out to the
next 1/32 m. Road candidates use
the same quantized lane table as the renderer and require at least 0.35 m
signed clearance or the estimated flare radius, whichever is larger. Earlier cell proposals win cross-cell conflicts within 1.5 m.
A small change of coordinates at the receiving edges compensates for
their reduced acceptance rate. Comparing **unfiltered** earlier proposals
keeps dependencies local to a narrow halo. The maturity and placement
calculations depend on island coordinates, so atlas layout and page order
can change without regenerating the pattern differently.

Pass an output span of at least `fly::crownCapacity` records to
`fly::fillCrowns(out, field, survey, region, page, laneWords, observed)`.
The page number uses the southwest origin of one 40,960 m island.
The function returns the number of records written, each with **page-local**
x and y. With `observed` supplied, measured Olden records are emitted
first and synthetic placements stop 1.5 m inside the crop. The source
detector leaves an outer guard of at least 3 m, keeping the nearest
synthetic and measured centres separated. No synthetic tree is inferred
for regions without a compatible Survey. A full buffer occupies 24 KiB.
The function has no per-page allocation after the library load.

## Synthetic forest test

[placement.py](placement.py) tests complete 510 m blocks excluded from
the cover model and the stand examples. A two-cell perimeter is omitted
because the maturity predictor reaches 20 m. The final fold spans 33,305
10 m cells. It compares inferred groups to the measurement-based EFC2
records, including gaps and cells with unsupported vegetation. This tests
geographic placement under spectral prediction, using the same supervised
detector as a target. The test does not provide stem or species truth
outside the laser survey.

The alternative uses a Poisson count with intensity proportional to
spectral cover, with the gain fitted on training cells. It samples
position independently within the cell and height-radius pairs from
the training distribution. The same altitude, vegetation and slope
gates operate on the cells. It omits lane exclusions.

| Held-out quantity | Measured envelopes | Generated | Linear Poisson |
|---|---:|---:|---:|
| Total | 98,316 | 97,442 | 102,365 |
| Occupied 10 m cells | 15,281 | 13,989 | 15,090 |
| Mean height m | 9.133 | 9.001 | 8.752 |
| Mean radius m | 2.139 | 2.145 | 2.087 |
| Median nearest neighbour m | 2.51 | 2.44 | 1.71 |
| Fraction with nearest neighbour under 1.5 m | .0057 | .0064 | .4149 |
| Neighbour height correlation | .721 | .663 | .000 |
| Neighbour radius correlation | .604 | .588 | −.003 |
| First harmonic at the 10 m pitch, x/y | .0026/.0027 | .0014/.0011 | .0032/.0031 |

For each scale, complete blocks inside the validation fold are used.
Counts include empty blocks. Height and radius measure means where both
models have trees. Crown area is the sum of projected disk areas divided
by ground area, allowing overlap.

| Scale | Blocks | Count MAE | Count correlation | Height MAE m | Radius MAE m | Area MAE |
|---|---:|---:|---:|---:|---:|---:|
| 10 m generated | 33,305 | 1.503 | .750 | 3.813 | .468 | .193 |
| 10 m Poisson | 33,305 | 1.614 | .744 | 3.368 | .459 | .234 |
| 50 m generated | 1,117 | 20.272 | .908 | 2.174 | .268 | .103 |
| 50 m Poisson | 1,117 | 21.441 | .914 | 2.271 | .327 | .101 |
| 100 m generated | 208 | 60.649 | .951 | 1.567 | .205 | .080 |
| 100 m Poisson | 208 | 69.558 | .948 | 2.165 | .325 | .078 |

Total count bias is −0.89%. Locally, the generated stands leave too many
10 m cells empty and underrepresent isolated trees and the tallest
heights. At 10 m the height error is greater than the independent draw.
The main gains are realistic inter-tree spacing, correlated sizes and
stand-level distributions.

The synthetic generator proposes translations of up to 0.5 m on each
axis when all points stay in the same 10 m cell. It permutes adjacent
position codes, four neighbouring height codes and four radius codes
using a deterministic island-local hash. A single packed addition applies
both shifts. The measured envelopes are never varied. Across the complete
409 × 409 cell synthetic validation square, [repetition.py](repetition.py)
found 71,789 distinct groups of three or more trees in 71,789 such cells,
even after subtracting the first position of each sorted group. Positions
alone gave 71,788 distinct groups. A development control with rotations
and reflections alone had 26,748 distinct groups in 71,799 such cells.
These exact comparisons do not rule out visually similar silhouettes.
The block statistics above were rerun after these changes and the new
clearance rules. This is a repeated spatial holdout comparison.

Transfer to the second island has no colocated laser ground truth.
There is no GPU rendering cost or image-quality inference in these tests.

## Cost of on-demand placement

Call `fly::warmCrowns()` during setup. In the timed development run this
took 2.29 ms. The 98,346-byte EFP1 library retains 721,120 bytes of
oriented records, 262,144 bytes of masks and 8,194 bytes of offsets.
`fly::fillCrownPage()` takes a 32 KiB span of `PackedCrown` values
and the same inputs as `fillCrowns`. Each eight-byte record carries two
1/512 m horizontal offsets, terrain height in 1/16 m units biased by
128 m, tree height and radius. The timings below used the original
bilinear terrain code. The current [rooting pass](../forest/rooting/README.md)
packs quarter-grid terrain height and reuses two constant midpoint bits to
track the intermediate surface. Read positions with `PackedCrown::xy()`
or `stemXY` before hashing or projecting. The dry-site test still uses the
host surface with denominator 320². Each call returns count and elevation
bounds. Once warmed, generation requires no per-page allocation.

On a two-island atlas, a single pinned CPU core generated the following
pages from resident inputs. Timings use the final dry-footprint algorithm
before five extra gate approaches in the lane table. Instance counts in
the final independent test were identical. These CPU timings cover
packing and bounds. Drawing and GPU transfers are separate.

| Region | Active pages of 102,400 | Records | p50/p95/p99/max records per active page | CPU ms | Wall ms |
|---|---:|---:|---:|---:|---:|
| Olden | 36,096 | 19,176,791 | 442/1240/1369/1699 | 492.84 | 492.84 |
| Fjord | 41,693 | 20,043,291 | 368/1209/1345/1592 | 552.19 | 552.24 |

A 4 km disk of page centres contains 3,069 pages. Four initial queries
near local (4,544, 3,136) m on Olden took 18.33–20.81 ms for 1,096,717
records. Near (−1,856, 3,136) m on Fjord, 1,499,792 took 41.92–43.64 ms.
Moving one page north adds 63 pages. Four repeats of 101 consecutive
shifts, including sparsely populated pages, produced the following times.

| Region | Mean new records | Maximum new records | p50 ms | p95 ms | p99 ms | Maximum ms |
|---|---:|---:|---:|---:|---:|---:|
| Olden | 20,546 | 29,607 | .428 | .737 | .893 | 2.069 |
| Fjord | 23,295 | 40,678 | .554 | 1.137 | 1.377 | 1.674 |

[The page test](../../tests/crowns-pages.cpp) checked all 204,800 island
pages. All 39,220,082 packed records passed range, terrain, lane and
packing checks. Every measured record survived. A second atlas layout
yielded identical output for every 31st page.

All resident eight-byte GPU instances would take 299.2 MiB.
[budget.cpp](budget.cpp) bounds two simultaneous disks using the maximum
over every camera page on each island, with a 10 m overhang, rounding
each occupied page to 128 entries. For a 4 km radius the total is
32.12 MiB. Adding 512 m of prefetch gives 39.43 MiB, or 42.72 MiB
including two sets of 32-entry draw groups and 65,536 extra near groups
per frame. This estimate excludes GPU geometry, host arrays and retired
pages awaiting fences. The wider streaming study is experimental.
These figures describe the generation API and its laboratory tests.
The flight renderer controls which pages it actually draws.

## Reproduction

Run from the project root using the same versions of the terrain, spectral,
building and road inputs. The detector uses `tools/lidar` and the existing
game assets. Building the synthesis library additionally needs the
`tools/sentinel` cache, NumPy and one BLAS thread. The spatial statistics
require SciPy. The game has no Python or TIFF dependency for this feature.
Prepare the [village survey](../villages/) and [lane inputs](../lanes/)
first, including [surface coding](../lanes/v02/). Build the base road
network before fitting driveway and gate connections. The additional
access routes use the exported tree list. This order avoids a circular
input dependency.

```bash
tools/lidar
tools/sentinel
mkdir -p .cache/crowns
make -s -j2 -f Makefile -f research/crowns/lab.mk BUILD=build-crowns \
    build-crowns/{crowns,crowns-pages,crown-bake,crown-check,crown-synthetic,crown-seams} \
    build-crowns/{crown-projection,crown-load,crown-obstacles,crown-calibrate,crown-pages}
python3 research/villages/access.py
mkdir -p .cache/lanes/low
build-lanes/lanes-build .cache/lanes/low/v2.efl
build-crowns/crown-bake .cache/crowns/baked.efc \
    .cache/villages/entry.tsv .cache/lanes/low/v2.efl
cmp assets/olden.efc .cache/crowns/baked.efc
build-crowns/crown-calibrate .cache/crowns/cells.raw
OPENBLAS_NUM_THREADS=1 python3 research/crowns/patterns.py \
    .cache/crowns/cells.raw .cache/crowns/baked.efc .cache/crowns/baked.efp
cmp assets/stands.efp .cache/crowns/baked.efp
build-crowns/crowns
build-crowns/crowns-pages full
build-crowns/crown-check test
build-crowns/crown-synthetic
build-crowns/crown-seams
build-crowns/crown-projection
build-crowns/crown-obstacles
python3 research/crowns/corruption.py build-crowns/crowns assets/olden.efc
python3 research/crowns/pattern-errors.py assets build-crowns/crowns-pages
python3 research/crowns/density.py assets/olden.efc
build-crowns/crown-pages .cache/crowns/{cells,synthetic,merged}.raw
python3 research/crowns/placement.py assets/olden.efc \
    .cache/crowns/{cells,synthetic,merged}.raw test
python3 research/crowns/repetition.py .cache/crowns/synthetic.raw
python3 research/crowns/export.py assets/olden.efc .cache/crowns/olden.tsv
python3 research/crowns/sites.py assets/olden.efc .cache/villages/entry.tsv
build-crowns/crown-pages packed
build-crowns/crown-load
```

The load benchmark stages exclusive temporary files `bench.raw` and
`bench.zst` in the working directory. Repeated bakes matched byte for
byte with earlier terrain. Current shoreline inputs and released asset
checksums follow. The final game lane table also contains access routes.

```
ebc80dd8097f19a8bbd89dc6f0855e83f26171ec11b9132520ed0d75a168395c  assets/olden.efh
cc2eb5fd01d576f86bd07c95e97ba0c0a89f538df64253745db4aa3ef3377717  assets/olden.veg
b0571d1dbd90e410e3a2b1d63c3f172043645967798b31c3408aeaf280d3346c  assets/olden.efb
e1d3bc6290709c2d679f2dae017876c01f23ffeb4e029b35b42192432cde3cb9  assets/fjord.efh
cfe271cf8774a1345769dbaff88c4d1b444f8bcf6e2a35d683109ebd346eebdf  assets/fjord.veg
6e4cb0d0ce721d215234390eadea9b8a3d6058f25e7280181d5366662bab31f5  .cache/lanes/low/v2.efl
167f5149c19bbb198c8fab83c3f96a75821784d5f285b7abfa87cb30582d999c  .cache/villages/entry.tsv
fae255e7176e61d8364fac1c389a1e695077467cb493f12172a8e6e6d0b781e9  assets/lanes.efl
ed26a17d19f597613247faffdc57a07994af69bf381ebea2ba54e98ad1dd310c  assets/olden.efc
64e31fe8aaeb7c48657344cddc64391a22318b2f41b4e7f3b0b7e28fb90f7336  assets/stands.efp
```

## Credits and changes

Terrain and surface data adapted from [© Kartverket](https://www.kartverket.no/),
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), using
[DOM](https://hoydedata.no/arcgis/rest/services/DOM/ImageServer)
and [DTM](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer)
exports. Contains modified Copernicus Sentinel data (2018). The measured crown
filter uses the 10 m NDVI nibble from `assets/olden.veg`. It never uses the
separate canopy channel derived from the same height survey. This distinction
keeps withheld heights out of the spectral predictor.

The [building survey](../villages/) uses Kartverket
[building points](https://wfs.geonorge.no/skwms1/wfs.matrikkelen-bygningspunkt?service=WFS&request=GetCapabilities).
The [road and trail survey](../lanes/CREDIT.md) includes NVDB Vegnett,
© Statens vegvesen, Statens kartverk, Kommunene,
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
The road network incorporates [N50 Kartdata](https://kartkatalog.geonorge.no/metadata/uuid/ea192681-d039-42ec-b1bc-f3ce04c189ac)
and data under the [Norwegian Licence for Open Government Data](https://data.norge.no/nlod/en/2.0)
distributed by [Statens vegvesen](https://dataut.vegvesen.no/dataset/vegnett-og-vegregulering-i-nvdb).
These sources are used to suppress collisions with the game’s fitted
building footprints and road corridors. Remaining estimates are quantized,
spatially ordered and used in a fictional flight landscape. Use for
visualization only.
