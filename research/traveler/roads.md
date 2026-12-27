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
   site the full fit yields 90 stretches covering 36.27 km. Neither
   the 17 m arterial nor a 6 m side street uses a painted-in image.

Withhold every fifth spectral profile, before either fitting boundary.
Over all 1,992 withheld sections, mean pavement score in the predicted
corridor rose from 0.697 to 0.773, and soft Dice overlap over the entire
48 m cross-section rose from 0.524 to 0.588. Both comparisons use all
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
