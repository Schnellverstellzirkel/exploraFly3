# Surveyed corridors

Use [Census 2025 TIGER/Line roads](https://www.census.gov/geographies/mapping-files/time-series/geo/tiger-line-file.2025.html)
for topology and the [four-band survey](canopy.md) for cross-sections.
The public map supplies a candidate alignment. Surface material and lane
counts are inferred. Some stretches may have changed between acquisitions.
The data are unsuitable for navigation.

Recent [topology-aware extraction work](https://www.mdpi.com/2220-9964/15/5/208)
motivated separating route continuity from the local pavement score.
Use a road graph already available for the site, then solve the two edges
jointly. This avoids inferring new connections between parallel tracks
or across a wide concrete yard.

1. Project to runway space. Merge collinear aliases while preserving
   branches. Sample at approximately 5 m intervals.
2. Across each normal, integrate the evidence for an open, nearly neutral
   surface with low near-infrared response and contrast at its two edges.
   Use half weights on both boundaries to avoid a lateral bias.
3. Solve for a sequence of lateral displacements and widths with a
   2D dynamic program. Penalize rapid changes of alignment or width.
   Resume across short gaps when tall vegetation obscures the ground.
4. Retain the locations and widths independently of any mesh. At this
   site the full fit yields 89 stretches covering 36.60 km. Neither
   the 17 m arterial nor a 6 m side street uses a painted-in image.

Withhold every fifth spectral profile, before either fitting boundary.
Over all 1,992 withheld sections, mean pavement score in the predicted
corridor rose from 0.705 to 0.777, and soft Dice overlap over the entire
48 m cross-section rose from 0.527 to 0.591. Both comparisons use all
candidate sections including those subsequently rejected. The baseline
uses the same smoothed centerline with a constant width for each class.
This checks cross-sectional consistency. The score is a spectral proxy
and adjacent samples are correlated.

Download the [Kerr County roads archive](https://www2.census.gov/geo/tiger/TIGER2025/ROADS/tl_2025_48265_roads.zip)
(SHA-256 `4591671c2ae46cb224128c6e2ce91af309621531751732a28d29b26c3a69c075`).
Use pyshp 2.3.1 and pyproj with the other survey dependencies.

```sh
python3 research/traveler/routes.py "$scratch/all" "$roads_zip" --check
python3 research/traveler/routes.py "$scratch/all" "$roads_zip"
```

## Grade, drainage and bridges

Within each road take a robust cross-section through nine elevations.
Fit a longitudinal height with a squared curvature penalty, measured
in metres so changing the spacing of survey stations does not change
stiffness. Downweight isolated residuals above 18 cm. The two smoothing
lengths are 8 m on local roads and 13 m on arterials. Solve a common
surface in overlap regions, with 0.9% crown drainage and a smooth verge.
Each tree, curb, lane and house must refer to that same surface.

[USGS elevation rules](https://www.usgs.gov/ngp-standards-and-specifications/lidar-base-specification-digital-elevation-model-surface)
explain why the ground at a bridge can follow the water. Group class 17
returns separately, require a supporting centerline and a plane consistent
with at least 70% of the measurements to 16 cm. The two resulting spans
measure 38.3 and 9.8 m. Restore the channel below each crossing and blend
towards the fitted plane only at its abutments.

On 7,347 station intervals, the 99th percentile of absolute road curvature
in the height field fell from 0.00646 to 0.00370 per metre. The maximum
fell from 0.05315 to 0.01599. Both use the fitted deck where present.
After adaptive triangulation at 7.5 cm tolerance, the corresponding
values are 0.00363 and 0.01473. Width estimates
and classification are still approximate. A road crossing between lidar
passes may differ from both surveys.

## Physical contacts

A height tolerance alone cannot preserve a shared boundary. With a
smoothed approach, the 38 m bridge initially met the road within
16.3 mm at its centre but missed the road by 201.4 mm at one corner.
Require all cells crossed by a deck's end segment to lie on the approach
plane. This constrains the adjacent sample centres within one grid
diagonal. Leave a 3 mm setback for separate depth surfaces. Pin the
samples before propagating subdivision decisions. The method is generic
to line contacts and leaves the rest of the landscape adaptive.

Across 804 probes at the two abutments of each bridge, the largest
setback was 4.6 mm and the smallest 1.3 mm. All were below the deck
at 3.8, 7.5 and 14 cm terrain budgets. These are geometric measurements
of the reconstructed surfaces. Their absolute accuracy depends on the
laser scan and plane fit.

## Surface parameters

[Joint colour and depth fitting](https://openaccess.thecvf.com/content/ICCV2025/papers/Chen_InvRGBL_Inverse_Rendering_of_Complex_Scenes_with_Unified_Color_and_ICCV_2025_paper.pdf)
motivated separating occlusion, surface response and geometry. A single
orthophoto cannot uniquely determine albedo and illumination. Use the
airborne laser returns to suppress canopy and roof colours, then fill in
missing ground from nearby trusted measurements at three scales. This is
a prior on local material continuity. It can miss hidden paths.

Preserve four fields at 2 m. The first is a neutral reflectance estimate.
The second combines a vegetation index and measured water support. The
third is signed distance to the nearest compacted surface within a 4 m
band. The last is the cosine-weighted fraction of open sky above the
estimated landscape, integrated over 16 azimuths. Local direct sunlight
comes from separate shadow queries.

The 25,763,936 byte payload delta-codes successive rows independently
for each material channel and each 16-bit elevation grid. An offline
comparison against unpredicted data recovered every base sample exactly.
The runtime builds the mip pyramid from these quantized values by box
integration and unbiased rounding. The archive is 11,482,575 bytes including the [runway profiles](grade.md).
The centreline and deck file occupies another 71,866 bytes.

## Continuous road shading

[Prefiltered lines](https://developer.nvidia.com/gpugems/gpugems2/part-iii-high-quality-rendering/chapter-22-fast-prefiltered-lines)
and [antialiasing of map joins](https://arxiv.org/abs/1906.11999)
motivate coverage of the union. A coverage blend of separately rasterized
strips would double-count the joins. Each 16 m cell references every
road interval whose envelope can reach it, including a 6 m filtering
margin. The static index is 729,884 bytes. Only 6,342 of 65,536 cells
are active. Mean interval count in those cells is 6.85, peak 20.

For axis coordinate s, lateral distance t, and radius r(u) = a + mu,
minimize hypot(u − s, t) − r(u). Setting the derivative to zero gives
u = s + |t|m / sqrt(1 − m²), clipped to the interval. Use that result
for the boundary. The dash phase uses the orthogonal projection on
the centreline and cumulative distance. The two projections differ
when the road widens. Markings take their scale from the [MUTCD](https://mutcd.fhwa.dot.gov/pdfs/11th_Edition/mutcd11thedition.pdf)
and [TxDOT drawings](https://ftp.txdot.gov/pub/txdot-info/hou/specinfo/2014/pdf/stdn5.pdf).
Their actual placement is inferred.

Project the two pixel edges onto the road normal. Use the exact
trapezoidal distribution to cover the asphalt boundary. On thin paint,
match the second moment of the projected pixel box and tent reconstruction
kernel. The parabolic kernel gives a closed-form integral at both edges.
Broken stripes use a separable estimate. Apply the same evaluation on
deck and ground.

```sh
make -f Makefile -f research/traveler/lab.mk build/survey-surface build/survey-crossing
build/survey-surface
tools/validate build/survey-crossing crossing.mp4
```

The six-second 60 Hz lateral pass integrates yellow contrast relative to
adjacent asphalt at 177 world-space lines on a deck. It measures the
uncompressed 1280 × 720 output. Across 63,720 samples on a Radeon 780M,
the change in integrated contrast from one frame to the next divided by
the median signal fell from 1.15% to 0.76% at the median, and 10.74% to
5.86% at p95. The previous kernel integrated a pixel box alone. Actual
illumination changes and temporal reconstruction are included in both.
