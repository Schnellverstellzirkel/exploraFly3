# Rubber, mineral chips and runway glare

At 142 seconds of [the Kerrville approach](https://youtu.be/SvJ_o_QdmI0?t=118),
inspect x 424–937, y 740–929 at 1920 × 1080 and step through adjacent frames.
Small, broken reflections ride on much darker deposits. In 82d792c two
bright, continuous ribs followed nearly every wheel pass. An absolute
contrast measurement across a track could still be excellent while its
length, polarity and change in motion were wrong.

[FAA runway research](https://www.airporttech.tc.faa.gov/Airport-Safety/Runway-Surface-Safety-Technology/Rubber-Deposits-Removal)
identifies the rubber laid down at touchdown.
[Figures 3 and 4 of a 2026 field study](https://www.mdpi.com/2412-3811/11/5/174)
show the distribution and microtexture of a different runway. They motivate
separate absorbing and polished components. The condition, groove pattern
and exact history of the Kerrville surface are unknown. The
[road photometry review](https://journals.sagepub.com/doi/10.1177/14771535261426481)
also discusses the roles of aggregate and binder. In the shader two
populations of finite wheel passes have pressure, lateral drift, age and
slip. On one pass a shoulder can burnish, on another the underlying
surface can absorb most of the incident light. The same contact history
abrades the markings. All positions are metres in the local runway frame.

[Geometric glint filtering](https://xavierchermain.github.io/publications/glint-anti-aliasing)
and [real-time glint lighting](https://arxiv.org/abs/2507.02674)
address the spatial and angular sampling problems. Here the sun is the
dominant source and a much cheaper approximation suffices. Translate an
anisotropic GGX distribution in slope space by the local patch mean.
This retains unit projected area. Integrating D(h) times h.z with 128
Gauss–Legendre elevations and 1024 azimuths gave 1 to 12 decimal places
at the centre and extreme shifts for three footprint weights. A 200,000
pair float32 check gave a maximum relative difference of 1.72 × 10⁻⁶ from
the direct double-precision slope formula and zero difference under
light/view exchange.

Hermite-interpolated unit noise on two axes has variance
(26/35)² / 12. Near its peak the GGX slope density has Gaussian curvature
corresponding to variance α² / 4. Subtract four times the resolved
patch variance from α² and restore it continuously as the projected
footprint grows. This approximates the central peak, leaving a broad
Smith visibility term. It makes no claim to fit the entire heavy tail.
Only at footprints under 42 mm do four jittered, fractured mineral chips
and finer grains contribute individually. Their mean coverage is about
0.305 across 200,000 uniform samples. A distorted lattice breaks up rows,
and the support of each softened chip stays inside one lattice interval.

## Native comparison

For a historical check, render `--airfield --single --capture` at 24 s.
At x 424–759 and y 802–921 subtract the mean of the samples eight pixels
above and below each centre. The 1st/99th percentiles in the pilot frame
are −11.8/+9.7 levels. They are −6.3/+6.0 in 56196c0, −6.4/+6.0 in
118a3ce, −20.0/+26.5 in 82d792c and −12.1/+16.1 with the new surface.
Those first two revisions also differ in camera, atmosphere and sun.

Isolate material changes by freezing all 82d792c assets, including the
track (SHA-256 prefix `3d329a3f3a97a7f5`). Estimate diffuse and binder
gains using paired ±15% radiance perturbations at 19 whole seconds from
12 to 30. Check the result on 16 other poses and four moving bursts.
Then decode the full 30 Hz exports and reference seconds 118–149. Use
one native sample per 4 × 4 group at least 12 px inside the runway
class, excluding publisher graphics. Intersect its ray with the survey
and project the local grade to get the runway tangent. Compare luma
differences across and along that tangent at eight pixels, and absolute
changes at the same pixel in consecutive frames. All are nonlinear
Rec. 709 luma levels. The sunward subset uses unpainted points within
5 m of centre, fewer than 85 m ahead beyond station 315, seen more than
9° left of the runway heading.

| Across / along RMS, mean absolute frame change | Pilot | 82d792c | Revised |
|---|---:|---:|---:|
| Runway, 9,297,299 samples | 10.72 / 5.51, 3.26 | 9.82 / 4.12, 2.39 | 10.01 / 4.52, 2.81 |
| Sunward, 1,191,131 | 12.31 / 5.51, 6.32 | 12.08 / 2.96, 3.62 | 9.70 / 3.74, 5.10 |
| Same bearing beyond 6 m, 493,691 | 6.04 / 3.07, 2.12 | 1.73 / 1.32, 0.86 | 4.46 / 1.89, 1.54 |
| Opposite beyond 7°, 77,044 | 2.23 / 1.27, 0.85 | 2.45 / 1.41, 1.19 | 2.99 / 1.82, 1.63 |

Mean absolute RGB error falls from 5.825 to 5.560 on the strip, 10.060
to 9.146 sunward and 6.777 to 6.231 on paint. It rises from 4.613 to
5.123 on the outer sunward pavement and 4.838 to 5.060 in the centre
dashes. Holding frames 10 and 11 of each second out of the pose fits
gives 619,088 samples, RGB error 5.726 to 5.469. These are other moments
of the same flight. Sunward change on these pairs is 4.71 to 6.01
against 7.40 on film. The simulated deposits are in different places.
Temporal difference error on the runway increases from 3.318 to 3.543.
On all 930 complete frames RGB error goes from 7.971 to 7.948 and
temporal error from 3.749 to 3.767.

Run each revision with the same pilot and a distinct output name.
The measurement requires FFmpeg, zstd, OpenCV and NumPy.

```sh
make -f Makefile -f research/traveler/gaps.mk -f research/traveler/lab.mk \
    build/fly build/survey-gaps build/traveler-timing
FLY_PILOT=default build/fly --airfield --glasses --film "$output" \
    --fps 30 --seconds 31 --mute --size 1920x1080
build/survey-gaps classes.bin
python3 -m research.traveler.aggregate classes.bin "$pilot" before.mp4 after.mp4
python3 -m research.traveler.aggregate classes.bin "$pilot" before.mp4 after.mp4 --holdout
build/traveler-timing 1920 570 160 1
```

Four interleaved pairs on a Radeon 780M gave median airport pass times
of 1.134 and 1.153 ms, total 5.005 and 5.081 ms. The unchanged resolve
pass varied by 0.039 ms. Check the reciprocal runway, the cross strip,
side views and close free looks separately. With the whole field of
view filled by pavement, airport time increased from 1.485 to 1.810 ms
and total from 2.70 to 3.16 ms across two pairs of 96 frames.

For a separate stability check, move an unaided camera at 120 Hz from
(−2.7, 430) m along the strip by 20 mm per frame, 1.6 m above ground,
pitch −35°, vertical field 32°. For 59 pairs, every second pixel of the
central 640 × 380 area was projected to the previous view through the
survey and sampled bilinearly. Median luma correlation with the previous
frame was 0.995 on the same ground points and 0.160 at fixed pixel
locations. This checks that the chips move with the road. Their actual
size distribution and contrast at such close range remain estimates.
