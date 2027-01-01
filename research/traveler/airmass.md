# Air over Kerrville

In [the pilot’s film at 118–149 s](https://youtu.be/SvJ_o_QdmI0?t=118)
the distant hills lose contrast towards a bright horizon. In
`99bca96` the sky averaged 2.2 Y′ codes too dark in 388,137 clear
12 × 12 tiles. Around the skyline, the land 800–1,600 m away was about
four codes too bright. At 3.3–8 km it was four codes too dark in
luma and almost ten codes too dark in blue. A uniform increase in haze would make some errors worse.

## Two optical paths

[Yue’s Chapman integral analysis](https://acp.copernicus.org/articles/24/5093/2024/acp-24-5093-2024.html)
describes the curvature that limits a slant through exponential density.
For a layer with scale height H above a sphere of radius R the tangent
column is approximately √(πR/2H) times the vertical column. In
[the airport shader](../../shaders/airfield_light.glsl) the reciprocal
interpolates between this limit and the high-sun result. This compact
approximation avoids a lookup table. The two scale heights are 4,905 m
for free air and 32 m for surface dust. Together they preserve vertical
optical thickness 0.155. Extinction at the field is 0.479 km⁻¹, close
to the finite path’s 0.478 km⁻¹. These are effective layers for this daylight condition.
One compressed film cannot identify aerosol size, vertical profile or
absolute radiance.

As in [the Prague sky model](https://cgg.mff.cuni.cz/publications/skymodel-2021/)
and [Hillaire’s real-time atmosphere](https://doi.org/10.1111/cgf.14050),
finite air and sky share the distant source. At optical depth τ we
reuse the transmittance T = exp(−τ) to weight one event by τT, leaving
1 − T − τT for subsequent events. This is a closure for straight paths.
It omits explicit changes of direction between events. On finite
paths, the narrow solar response and local ground return dominate
initially. A broader phase and bluer source take over as the path
lengthens. The sky separates the first event in the low layer, the
higher-order diffuse return and a forward lobe. The solar core and disc
stay unchanged. The angular lobes approximate a broadband response at a
fixed sun angle. [Particle scattering](https://doi.org/10.1111/cgf.15010)
can be much more structured.

A diagnostic readback sampled linear RGB and depth every fifth frame.
It yielded 1,058,840 pure tiles over sky, skyline, port pane and land.
The calibration used nonnegative scene-linear source coefficients and
a first-order estimate of the camera response to a change in radiance.
It penalized large shifts around the whole hemisphere at heights up to
1,200 m. The inputs to the shader are altitude, distance and directions
in the world. [Eight check intervals](compare.py) of one second each
were excluded when fitting sky coefficients. They were also inspected
during development, so they check interpolation within the flight.
[The earlier approach at 110 s](https://youtu.be/SvJ_o_QdmI0?t=110)
also shows a blue-grey band of terrain under a much lighter sky.
The extra test view at about 120 m has a different cabin orientation
and no calibrated pose. It is only a qualitative check.

## Native film

Compare `99bca96` to the four atmosphere and horizon changes through
`03bebc4`. Both exports use the [same geometry masks](gaps.md) and
1,848,679,680 supported pixels. Values are mean absolute errors in
decoded 8-bit RGB and in the change in Y′ from the previous frame.

| Region over 930 frames | RGB | Temporal Y′ |
| --- | ---: | ---: |
| Sky | 4.921 → 4.225 | 0.858 → 0.835 |
| Skyline | 6.733 → 6.205 | 2.060 → 2.038 |
| Port pane | 7.809 → 7.099 | 2.052 → 2.043 |
| Three regions including edges | 5.829 → 5.184 | 1.376 → 1.355 |
| Same regions in 240 check frames | 5.911 → 5.364 | 1.540 → 1.523 |
| Whole frame | 7.533 → 7.358 | 3.675 → 3.664 |

The port pane includes land. Its glass was unchanged. With a separate
[angular mask](skyline.py) from −0.75° to +1.5°, RGB went from 6.846 to
6.389 and temporal Y′ from 2.531 to 2.512. Ground stayed at 7.68.
The moving exposure and reflections also affect the runway (5.91 → 5.92)
and the nose and deck (12.67 → 12.74).

The first two changes through `7d9fbeb` already achieved 7.361 RGB and
3.665 temporal Y′ overall. At that stage a depth diagnostic in the
3.3–8 km skyline band gave RGB 8.82 → 6.31 using unencoded 4 × 4
cell means compared with the recording every fifth frame.

Dark streaks in the recording remain uncertain. A trial localized
scattering volume gave only about 0.007 estimated whole-frame RGB
improvement and added 291 shader instructions. Its location and motion
were poorly constrained. The existing [high ice](skyline.md) stays in
place. A softer global exposure response reduced a sky residual and
increased error across the other sampled tiles. Both camera modes
keep their existing metering. Even at similar angles, remaining colour
errors can have opposite signs across the windows. At 2.4–6° elevation
and 20–23° solar separation the mean RGB residual behind the front
pane was (+5.9, −2.3, −3.9) on 8,521 pure 24 × 24 tiles and
(−0.5, +9.8, +16.3) behind the port pane on 1,910 tiles.

## Above the approach

A free look from 3,200 m exposed an almost uniform band of air extending
well down into the hills. Integrating the two finite extinction terms
vertically gave 0.00042 × 4500 + 0.00027 × 340 = **1.982** before
averaging transmissions, over twelve times the sky’s vertical depth.
The earlier treatment describes horizontal paths near the field.

The revised finite path conserves both extinction at the field and the
vertical column. It uses the same 3,400 m half-height for the free air.
Near the ground, a well-mixed base has density
`(1 + (z/H)²)^(-3/2)` and H = 220 m. The primitive z / √(1 + (z/H)²)
has a finite limit H. The shader rationalizes the divided difference of
the primitive so that level flight needs no special approximation.
The two coefficients, in halvings per metre, give mean vertical depth
0.15491. Source weighting preserves the calibrated ratio at field level.
Clear and dusty routes lose contrast above this layer. Sky and finite
paths remain distinct approximations between the two limits.

A downward sky ray can pass above the Earth. Reflect its slant about
the tangent and subtract the upward part behind the camera. The
[reference calculation](airmass.py) compares both layers with numerical
integration over 3,601 elevations from the apparent horizon to the
zenith at each of nine heights up to 4,800 m. With double precision
the worst relative column error is below 0.37%. The mixed-layer mean agreed
with quadrature within 10⁻⁸ on 6,561 endpoint pairs.

The clearer view revealed another issue. Beyond the [elevation grid](skyline.md)
a single surveyed ridge could propagate over 100 km as a radial streak.
Following the [spatial trend and variogram model](https://www.gstat.org/gstat.pdf#page=7),
fit a plane to the 384² outer grid. The residual’s covariance falls to
about half over 5 km. On rays that leave the grid before hitting land,
estimate the distance beyond the last sample with a flat continuation.
Decay that sample towards the plane at the grid edge with a 5 km half
distance, then intersect the same curved ground as before. Refitting
the plane without the outer 5,120 m and predicting along normals from
that cropped edge reduces the RMS error against the removed outer row
from 48.07 to 38.28 m. At 10,240 m it goes from 56.55 to 39.88 m.
The covariance estimate used the full survey. This extension supplies
only a distant air path. The game has no detailed terrain, shading or
contact surface outside that survey.

## Motion and cost

I flew without a cabin at (0, −1150) m, facing each cardinal direction
at heights of 25, 95, 210, 440, 820 and 1,620 m above the runway datum.
At 210 m in the unaided view, the median largest one-row luma drop per
column in the horizon region was (10, 30, 16, 24) → (11, 20, 12, 18)
codes in heading order. At 1,620 m the relief became more visible and
the same measure increased from (10, 10, 12, 10) to (17, 17, 21, 16).
I used the central 960 columns from row 355 to row 552 + 0.31 per
metre of height. These drops include actual edges in the landscape.

For two 112-frame F4 turns at 60 Hz I advanced one metre north and
turned 0.32° per frame, at pitch −2° with a 43° vertical field of view.
Compare the previous frame at the current ray direction by bilinear
sampling. Average absolute Y′ differences over the central 640 columns
and rows 185–624 in 1920 × 1080 frames, then take the median over
frame pairs.
The middle band has absolute ray elevation sine at most 0.05. Rotation
alone leaves residuals from parallax, contrast and changes in exposure.

| Height and initial heading | Above | Middle | Below |
| --- | ---: | ---: | ---: |
| 210 m, 138° | 0.083 → 0.079 | 0.130 → 0.117 | 0.405 → 0.396 |
| 3,200 m, 232° | 0.056 → 0.060 | 0.038 → 0.048 | 0.042 → 0.070 |

At 3,200 m the middle band previously covered an almost flat colour.
In the frame 72 crop, the standard deviation of Y′ on the central
640 columns of rows 555–629 went from 2.4 to 7.8 codes. These tests
measure temporal stability under motion, with no corresponding recording.
The free views and turns passed Vulkan synchronization validation.

On a Radeon 780M with Mesa 25.2.8, four interleaved pairs in each
mode used frames 390–509, with 96 warm-up frames before a run. Median
airport pass means were 1.367 → 1.389 ms with F4 and 1.281 → 1.357 ms
unaided. Total GPU frame medians went from 5.115 to 5.165 ms and
3.804 to 3.981 ms. Other passes varied between runs too. The median
airport shares of those times were 26.87 → 26.85% and 33.67 → 34.08%.
The AMD compiler reported 14,743 → 14,888 instructions for the airport
compute shader, still 128 vector registers, eight waves per SIMD and
no spills. A trial skipping the sky integral below a mixing weight
of 1/65,536 changed airport cost by +0.007 ms with F4 and −0.025 ms
unaided in two further pairs. The continuous version remains in use.

### Repeat

Use the [local comparison procedure](gaps.md#repeat-on-a-new-build) on
both versions, retaining one label file. BEFORE and AFTER are the two
local archives from `gaps.py`. The preview specifies height above local
ground in metres.

```sh
python3 -m research.traveler.airmass --valley assets/kerrville.valley.zst "$BEFORE" "$AFTER"
python3 -m research.traveler.skyline "$SOURCE" "$GAME"
make -f Makefile -f research/traveler/lab.mk build/traveler-probe build/traveler-timing
build/traveler-probe .cache/upper.png 12 12 1600 1 1 0 -1150 3200 250 -3 32
build/traveler-probe .cache/high.png 12 12 1600 0 1 0 -1150 3200 250 -3 32
build/traveler-timing 1920 390 120 1
build/traveler-timing 1920 390 120 0
```
