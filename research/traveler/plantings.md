# Kerrville roadside plantings

During [the approach](https://youtu.be/SvJ_o_QdmI0?t=125) a group of
small trees passes in front of the woods beside the highway. The
[2018 USGS scan](https://data.usgs.gov/datacatalog/data/USGS%3Ab7e353d2-325f-4fc6-8d95-01254705638a)
actually contains these trees. Its canopy fit required six supported
cells. Many young trees at the curved entrance produced only two to
five elevated cells, even with multiple echoes per pulse. Four other
apparent crowns correspond to narrow, nearly level utility crossarms.

For this open commercial district we adapted the joint use of canopy
height and optical vegetation indices from [SAM-Stars](https://doi.org/10.1002/rse2.70117)
and [NAIP and elevation fusion](https://doi.org/10.3389/ffgc.2026.1954252).
The data cover two dates. A dark, compact optical island in the
[August 2024 four-band survey](https://planetarycomputer.microsoft.com/api/stac/v1/collections/naip/items/tx_m_2909908_nw_14_060_20240820)
suggests a footprint. Check near-infrared response and local shade
before searching for penetrating pulses. On this ortho the laser
centroids of isolated plants are about half a metre right and a metre
down the runway from their leaf centroids. Only the search aperture
uses this offset. The laser returns place the stems.

The [urban tree database](https://research.fs.usda.gov/treesearch/52933)
illustrates why a species and age estimate would help predict height.
Those are unknown. For an isolated plant use the area-equivalent
optical radius, adding the estimated radial growth to the old laser
height up to two metres. Clumps can still merge. Leave the continuous
riparian grove to the [forest estimator](canopy.md). The same survey
recipe now runs the second pass before road clearance. It updates
seven existing trees and adds 29. All pass the wall and road tests.
The packed update retains unrelated records in their original order.
The new trees cast real sun shadows. The shipped ground atlas retains
the earlier diffuse sky fraction beneath these small footprints until
the full terrain is baked again.

## Independent observations

For a local check on the entrance verge (x 201–275 m, y 320–421 m),
withhold all returns of every seventh GPS time bucket using
[the survey split](returns.py), before estimating ground or matching
the islands. Of 31 first echoes between 1.3 and 5 m above ground,
the previous envelope covers none. The revised envelope covers 18,
including all 14 above 2 m. Mean absolute height error falls from
2.20 to 1.19 m. Neither envelope covers any of 2,392 held-out ground
cells clear of elevated neighbours in the training data. The very
small sample includes other low objects. It tests recovery on this
verge alone.

Native 1920 × 1080 frames show the two rows crossing each other as
the viewing angle changes. There is a residual registration error.
With the intermediate revised trajectory, the row projects 10–20 px
too far right at 125–130 s. In a 660 × 200 right-field crop over
300 frames, restoring the trees alone raised RGB MAE from 10.12
to 10.21 and temporal Y error from 2.74 to 2.84. We retained the
measured world positions. Independent aircraft and lighting checks
address projection and contrast. Moving glints follow two opposing
streams of traffic and are excluded from the planting survey.

## Light at ground level

The off-sun field, distant crowns and highway were all too dark at
several hundred metres. In the sunward direction the bias reversed.
The [GOES atmospheric model](https://www.star.nesdis.noaa.gov/goesr/documents/ATBDs/Baseline/ATBD_GOES-R_Aerosol_Optical_Depth_v4.2_Feb2018.pdf#page=27)
treats the light returned by terrain as a contributor to path radiance.
A near-horizontal path just above the field sees approximately half a
sphere of ground. Add its estimated diffuse radiance to the local air
source, attenuated with the shallow aerosol profile. Zero range still
gives zero air light. Refitting the angular split at the same time
narrows the solar peak. The lobe parameter equivalent to g changes
from 0.59 to 0.67. [Measured variability](https://acp.copernicus.org/articles/21/15023/2021/acp-21-15023-2021.html)
supports larger values for coarser aerosol populations. These are
effective daylight RGB coefficients, without a local aerosol sounding.
An open-field return alone can be excessive over kilometres of woodland.

Compare the same continuous 30 Hz recording path with all plantings
enabled and the same camera. The unregistered crop (x 1260–1919,
y 408–607, reference 125–135 s) drops from 10.214 to 9.176 RGB MAE
and 2.836 to 2.813 temporal Y MAE. Over 22 full native frames through
142 s the mean drops from 9.700 to 9.620. The seven [check](compare.py)
frames within that interval drop from 9.340 to 9.279. Exposure
adaptation is active throughout. The camera output is read before
video encoding and includes the sensor and window effects.

## Road and crossing

The highway remained more than twenty code values dark at some
off-sun angles. The crossing also shaded its road differently from the
approaches. Surveyed visible brightness provides a relative check.
On the arterial through the inspected retail area, sample at 35% and
65% of each half-width. The central 80% of 2024 ortho luma samples
spans 165–187 codes. The fitted diffuse values for the weathered
aggregate are estimates. Photographic codes alone cannot give absolute
reflectance.

Following [dry and wet asphalt measurements](https://www.nads-sc.uiowa.edu/dscna/2005/papers/Rendering_complex_materials_driving_simulators.pdf#page=4),
use different light integrals for the sun and sky. The weathered
[binder](pavement.md) model fitted at roughness 0.512 supplies both.
For the sky, integrate its directional reflectance over a unit-radiance
hemisphere. Fit a two-term approximation to 81 elevations by cosine.
The independent comparison uses 192 × 192 Gauss–Legendre nodes at
the 80 intermediate cosines. Maximum absolute error is 0.00232.
Run from this directory with NumPy and SciPy installed.

```sh
python3 -c 'from asphalt import sky_fit; sky_fit()'
```

Approximate exposed binder at 60% of the projected area. Reflect part
of the sky and subtract the corresponding diffuse exit. Compute the
direct lobe separately. Deck and ground share this approximation.
Allow a footprint three times longer along a road than across it before
returning to the coarser material survey. At 1280 × 720 the existing
[bridge traversal](crossing.cpp) checked 63,720 marking samples over
360 frames. Normalized temporal change was 0.96% median, 6.12% at p95
and 8.74% at p99. The fitted sky term assumes diffuse lighting and
does not reconstruct a reflected skyline.

## Short and upright leaves

[Grassland radiative transfer work](https://www.sciencedirect.com/science/article/pii/S1574954125000779)
treats management, leaf angle distribution, transmission and the soil
boundary as separate contributors. Keep the [existing cut layer](field_light.md).
Let a fraction of its area be upright leaves of uniform azimuth.
Estimate that fraction from surveyed vegetation activity. At zenith
angle θ these leaves present mean projected area 2 sin(θ) / π, while
the random fraction presents 1/2.

For either sign of transmission, the product of the leaf cosines
integrated over upright leaves is the [spherical phase](../botanics/README.md)
at the **azimuth** difference times 3/4 sin(view) sin(sun). This follows
by integrating the positive and negative parts of the product of two
cosines over a circle. Combine the two populations before dividing by
their combined projected area. This also handles directly overhead
views, where the upright term tends to zero regardless of azimuth.

With 8,192 midpoint normals, 513 azimuth differences, 13 light and 13
view zenith cosines and upright fractions of 0.26, 0.44 and 0.62,
maximum normalized phase error was 0.00028 against the circular
integral and exact spherical expression. The grass composition,
spectral transmission and diffuse amplitudes are daylight estimates
informed by native RGB residuals grouped by material and direction.
They have no local leaf spectrometer calibration. Isolated trees
also receive an estimate of reflected ground light from below.
The [blocked sky fraction](field_light.md#woods-and-haze) reduces this
contribution where neighbouring crowns shade the ground.

## Combined checks

The unmarked service drives also showed an unrealistically broad
transition into grass when viewed from above the road. Narrow the
signed-distance filter only for resolved edges and use the same
footprint-filtered stone variation as the other pavement. This
contributes little during landing. Check it from 24 m above the
entrance at (198, 284) m looking 11° right, pitched 12° down, and
43 m above (104, 138) m looking 41° right, pitched 15° down.

These measurements compare `892f465` with the full field revision.
Both use trajectory `91c16da`, fence `3d16333` and 12 warmup draws.
No traffic or later skyline revisions are included. Run all 930
1920 × 1080 frames at 30 Hz, reading camera RGB before video encoding.
Sample native pixels at (4 + 8i, 4 + 8j) over the whole view with
the [same exclusions and temporal metric](compare.py). The two crops
use every pixel with no registration.

| Measurement | Before | Revised |
| --- | ---: | ---: |
| 930-frame lattice RGB MAE | 9.537 | 9.346 |
| 930-frame temporal Y MAE | 4.081 | 4.072 |
| Eight check views, lattice RGB MAE | 9.060 | 8.919 |
| All three channels within 8 codes | 46.02% | 47.21% |
| 623 × 221 at (1260, 391), 131 s RGB MAE | 9.344 | 7.765 |
| 660 × 200 at (1260, 408), 125–135 s RGB MAE | 10.143 | 8.617 |
| Same 300 frames, temporal Y MAE | 2.754 | 2.797 |

The moving crop still has a temporal penalty. Repeating the revised
render with the earlier tree inventory gives 8.572 RGB and 2.705
temporal Y there, consistent with the residual projection error
of the rows. The bridge pigment contrast also falls from 24.31 to
17.22 codes. Its normalized p95 change rises from 5.79% to 6.12%.

Alternating 96-frame runs before and after the revision on a shared
Radeon 780M gave the following GPU times at 1920 × 1080. The columns
report the range across two runs. Clock variation also affected
unmodified passes, so the ranges are more informative than a single
percentage.

| First frame | Earlier airport mean | Revised airport mean | Earlier full median | Revised full median |
| --- | ---: | ---: | ---: | ---: |
| 0 | 1.29–1.38 ms | 1.28–1.34 ms | 5.85–6.10 ms | 5.89–6.12 ms |
| 350 | 1.10–1.17 ms | 1.17–1.21 ms | 4.36–4.74 ms | 4.63–4.82 ms |
