# Scatter across the forward acrylic

In the [native approach](https://youtu.be/SvJ_o_QdmI0?t=118) the white
stroke at the right crosses trees, road, grass and horizon. Grass at the
left was too bright in the simulation. The stroke and the broad wash
need separate checks.

## Light and geometry

[Toet and Alferdinck](https://publications.tno.nl/publication/105310/3J08H8/toet-2013-effects.pdf#page=8)
measured windscreen scatter over several source and view directions.
[Glazing halo measurements](https://link.springer.com/article/10.1007/s40940-024-00281-0)
distinguish the peak from angular extent. Keep the circular solar core
and elongated halo of [horizontal wear](screen.md). Its long tail carried
too much light onto lower terrain. A cutoff in cabin elevation alone
darkened the moving blade and runway too. Instead project the change
between sun and eye rays onto the curved pane's local upward tangent.
For projection d and ray cosine μ, weight the halo by
`1 / (1 + (1 − μ) (2 d)⁶)`. This smooth empirical window suppresses
large transverse deflections and leaves the core intact.

[Turquin's compensation analysis](https://blog.selfshadow.com/publications/turquin/ms_comp_final.pdf)
motivates checking the energy removed by a lobe approximation. Integrate
the removed part over the exit hemisphere with a cosine weight and divide
by π. On the six fit poses a 96 × 48 equal solid angle quadrature gives
0.0248, 0.02685 and 0.0298 at p5, median and p95. Doubling both dimensions
gives 0.02683 at the median. Redistribute 0.027 with the projected area
toward the sun and the sheet transmission toward the eye. Use the same
two-interface polarization average as the side lights. This is a
directional estimate for this material and range of incidence. The
absolute scattered flux and the share absorbed are unknown.

[Hayes et al.](https://arxiv.org/abs/2610.34632) separate road and
reflection by their different motion. Here the head moves independently
of both. Test a straight ridge in camera coordinates, on the fitted
[curved sheet](rig.md), and reflected from a deck plane at
z = −0.22 m. Search 21-pixel sections of the rectified strip for
bright ridges, fit with a soft absolute loss, and measure perpendicular
error. Over 956 detections in the fit windows the medians were
34.6, 4.2 and 4.9 native pixels. A line at a free constant depth
fitted at 1.56 m with 3.2 px error. The reflection of
the receiver casing itself was over 60 px away. The pilot footage does
not isolate the cause or support a new depth constraint.

On the acrylic chart two bright sections persist around 230 and 320 mm
along the same line. Model a narrow scattering region there, with two
anisotropic slope distributions evaluated from the incident and exit
directions in the local chart. Widen it by the projected footprint and
reduce its peak to preserve area. The angular support, scales, finish
and physical origin are estimates. This material works from the moving
eye for both viewing modes. No film data is sampled by the renderer.

## Measurements

Generate [geometry labels](gaps.md) once (here at 49712bb) and reuse
the same file when comparing later builds.

```sh
make -f Makefile -f research/traveler/gaps.mk build/survey-gaps
build/survey-gaps .cache/classes.bin
build/fly --airfield --glasses --film game.mp4 --fps 30 --seconds 31 --mute --size 1920x1080
python3 research/traveler/compare.py "$SOURCE" game.mp4
python3 research/traveler/veil.py "$SOURCE" .cache/classes.bin game.mp4
```

Use [compare.py](compare.py)'s six fit poses and the one-second windows
starting at those poses for the streak. Withhold seconds 8–10, 14–15,
17–18, 20–22 and 28–30 inclusive (390 frames). Inspect the remaining
360 frames as a second block for the final lobe. Corrections to the first
version were informed by its full-film and first-block results. Prior
tracking, light and cabin solves share this flight. Sunward ranks the
upper quarter of poses by the 95th percentile of μ in the aperture.

| Native RGB MAE / temporal Y′ MAE | 5fe2487 | de297ac | a27f6d2 |
| --- | ---: | ---: | ---: |
| 930 frames | 8.687 / 3.875 | 8.580 / 3.892 | 8.518 / 3.879 |
| Held 390 | 8.327 / 3.991 | 8.337 / 4.000 | 8.275 / 3.997 |
| Additional 360 | 9.124 / 3.702 | 8.902 / 3.727 | 8.839 / 3.704 |
| Sunward 233 | 8.558 / 3.357 | 8.664 / 3.356 | 8.527 / 3.368 |

Whole-film PSNR improves from 25.15 to 25.28 dB. The share within eight
codes on all channels rises 47.30 → 47.96%. Sunward temporal error
still rises. On pure 24 × 24 tiles [veil.py](veil.py) compares
mean RGB at native scale.

| RGB MAE | 5fe2487 | de297ac | a27f6d2 |
| --- | ---: | ---: | ---: |
| Land | 7.72 | 6.84 | 6.86 |
| Left land | 10.28 | 8.10 | 8.41 |
| Right land | 5.85 | 5.92 | 5.72 |
| Land at vertical direction cosine difference ≥ 0.60 | 13.63 | 10.20 | 10.21 |
| Runway | 4.67 | 5.03 | 4.82 |
| Blade | 5.67 | 7.49 | 5.14 |
| Sky | 4.60 | 4.76 | 4.54 |

A temporary material readback every fifth frame finds 54,530 pure
managed grass tiles. Require all 36 samples per land tile to resolve as
managed cover. Left/right signed Y′ changes from +4.16/−2.46 to
+1.57/−1.58. Within 0.25–0.30 surface/view cosine the bias changes from
+3.57/−4.83 to −2.05/−4.56. Median left contrast there rises from
1.82 to 2.00 against 3.72 recorded. Dark ground and soft detail remain.

Streak contrast uses 10 sections of a 60 × 200 mm patch centred on the
physical line. In each section average a signed transverse high pass
clipped at ±24 codes. Subtract the average of the two outer strips'
peak responses from the central peak. A nearby building, horizon or
passing blade can still contribute. Contrast improves 0.02 → 2.08
against 3.67 recorded. Profile MAE falls 5.19 → 4.29, but the error
of its frame differences rises 1.30 → 1.39. Native still contrast at
t = 13 s is −0.26, −0.22, 6.32 and 6.30 in 56196c0, 118a3ce, de297ac
and a27f6d2 against 5.66 recorded. At 24 s the corresponding values are
0.87, 0.87, 0.26 and 0.22 against 0.57. The first two builds use single
draws. The last two use twelve repeats per pose. The eight check stills
improve from 8.111 to 8.085 RGB MAE.

A 29-frame head turn from 13 s applied 273 horizontal counts at
0.0022 rad per count on frame 2. The streak patch stayed in view.
Its mean frame-to-frame absolute change was 6.50 codes in glasses
and 1.61 unaided, including terrain and blade. Six other looks covered
the sill, both sides, arch, sun and 2× zoom.
The native probe passed Vulkan synchronization validation.

On a shared Radeon 780M, [the same ABBA BAAB timing protocol](glaze.md)
between de297ac and a27f6d2 gave median paired changes of +0.021 ms for
airport and cabin combined and +0.049 ms per frame. Unchanged terrain,
tree and resolve stages together also varied by +0.021 ms. Unpaired
frame medians were 4.789 and 4.977 ms.

## Grazing exits and the sunlit trees

Tree crowns on the left looked pale at 118–122 s. To
[separate exterior stray light from camera response](https://optics.synopsys.com/hc/en-us/articles/48415676148499-External-Stray-Light-Analysis-for-Automotive-Windshields),
instrument the scene-linear signal before metering and flare.

In a temporary build after the [branch corrections](stems.md),
evaluate `throughCabin` on the same ray with the exterior set to zero,
then one. Their difference gives the exterior gain. Read direct and
diffuse foliage light and air separately. Over 13,038 interior foliage
samples at 0.80 ≤ μ < 0.85, glass and cabin contributed 75% of mean
radiance, air 11%, skylit foliage 9% and directly lit foliage 5%.

Then subtract an evaluation with only the broad solar term disabled.
Keep the narrow peak, abrasion, blade, extinction and background.
Use nine rays per pure 24 px tile every fifth frame, excluding the side
joint. On opaque scenery within 330 m the halo supplied 41% at
0.75 ≤ μ < 0.80 and 46% at 0.80 ≤ μ < 0.85 (1,381 and 1,027 tiles).
Delivered biases were +14 and +17 luma codes. Only the model permits
this separation of light sources.

[Walter et al., figure 2](https://www.graphics.cornell.edu/~bjw/microfacetbsdf.pdf#page=2)
show broadening of the transmitted lobe at oblique angles. For the
[acrylic proxy](screen.md), the angle inside is
`r(θ) = asin(sin θ / 1.493)` for exterior exit angle θ. Using only
the local derivative over-brightened the nearest trees. Approximate
the secant over a finite deflection by `r′ + Δ r″ / 2`. For the
meridional component Δ of a chord with uniform azimuth, the mean is
zero and the second moment is half the squared chord, `1 − μ`.
With `c = cos θ` and `k = 1.493² − 1` the mean square scale is

```
s² = c² / (k + c²) + (1 − μ) k² (1 − c²) / (4 (k + c²)³)
```

Use `1 / (1 + (1 − μ) (27 d² s²)³)` in the wear window above.
The six fit windows favoured squared scales near 27–29 using a local
logarithmic exposure approximation. Surface slopes and their azimuthal
distribution remain estimates. [Quadrature](veil.py) gives diffuse
equivalents 0.0471, 0.0529 and 0.0607 at p5, median and p95. Doubling
angular resolution changes the median by 0.00003. Return 0.052 through
the sheet, weighted by projected solar area. Pass `scale=None` to
`quadrature` for the previous model.

Repeat the commands above with labels frozen at `c5ba391`. These
predate a propeller timing correction. The full-frame metrics use only
the publisher mask. Trials on this flight informed the final choice.

| RGB MAE / temporal Y′ MAE | 85bbbb4 | Finite width |
| --- | ---: | ---: |
| 930 frames | 6.9899 / 3.5315 | 6.9644 / 3.5257 |
| Held 390 | 6.6099 / 3.5924 | 6.5777 / 3.5835 |
| Additional 360 | 7.3772 / 3.3747 | 7.3546 / 3.3710 |
| Sunward 233 | 6.3494 / 2.9993 | 6.3008 / 2.9976 |

PSNR rose 26.82 → 26.86 dB. The share within eight codes dropped
59.51 → 59.29%. Pure 24 px tile RGB MAE fell 6.498 → 6.278 on
land and 4.488 → 4.409 on pavement. Sky and cowl errors rose
3.801 → 3.860 and 4.414 → 4.449. Of 42,418 unshadowed turf tiles
sampled every fifth frame, 6,510 faced within 5° of the solar azimuth.
Their Y′ bias shifted −0.32 → −2.76 and MAE fell 8.41 → 8.26.

Keep the [mesh labels](stems.md) fixed every fifteenth frame.
Among 61,710 native 4 × 4 patches on mesh foliage, RGB MAE fell
13.78 → 11.63. At 0.75 ≤ μ < 0.85 the 34,084 samples improved
16.12 → 12.15. RMS contrast rose 1.97 → 2.13 against 3.49 recorded.
Within 150 m, 5,020 patches worsened 13.51 → 13.65. A scale of 24
with 0.048 diffuse return reached 6.9601 whole-film RGB MAE but
raised this nearby error to 15.31.

Test both modes in 211 frames of piloted flight at 30 Hz with a ±27°
head sweep and seven held looks, three at 210 m above terrain.
Eight moving and seven held stills per mode showed mean absolute Y′
changes of 0.56 with glasses and 0.30 unaided. Vulkan synchronization
validation passed. On the shared Radeon 780M, alternating the two
airport pipelines at 14 approach poses and eight off-axis looks with
ten timed draws each gave median paired changes of +0.004 ms for the
airport and +0.017 ms overall. Unchanged woodland varied by +0.007 ms.
