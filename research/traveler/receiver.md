# The receiver at the right edge of the windshield

Watch five frames of [the landing](https://youtu.be/SvJ_o_QdmI0?t=136)
starting at 136.133 s. Crop 290 × 169 from (1620,806) at 1080p30.
The rotating propeller darkens the silver housing, power lead and
[cloth](pile.md) together. The old housing missed the shadow and had
no separation of direct and indirect light. Adding the blade test alone
caught only part of the lower edge.

## Locating the case

Keep the [camera solve](rig.md) fixed to isolate the depth ambiguity
in [tracking rigid motion](https://openaccess.thecvf.com/content/ICCV2025/papers/Chen_Back_on_Track_Bundle_Adjustment_for_Dynamic_Scene_Reconstruction_ICCV_2025_paper.pdf).
Checking 22 details on the receiver, aerial and cable with reciprocal
Lucas–Kanade flow gave weak depth information. For example, freeing one
front corner near (1821,910) moved it from .956 to 1.089 m while improving
its median withheld reprojection error by only .7 px. The two sides of
the aerial suggested opposite depth corrections.

[The episolar constraint](https://ieeexplore.ieee.org/document/6619029/)
relates monocular shape to shadow correspondence. Here the
[measured sun, shaft and blade](sunlight.md) give the occluder's pose
independently of the receiver. Search 24 bearings across the side plate,
from (1744,892) to (1804,932) at 20 × 8 px intervals. For each bearing
sweep optical depth from .80 to 1.25 m in 1 cm steps and project the point
through every measured camera pose. Score the cosine similarity of the
predicted shadow and the positive pulse in native Y′ capped at 100.
Require Y′ above 24 in the middle frame and above 50 in each neighbour,
a squared coverage sum of at least one, and similarity above .45.

With the same split by whole seconds as the sun survey, the four column
medians were .960, .950, .945 and .910 m using 24 qualifying rays.
Refitting on the other seconds gave .970, .980, .960 and .860 m with 19
qualifying rays. Fit one rigid shell to the visible corners, this depth
range and the support of the raised instrument cover. Dimensions are
estimates from one recording.

## Rendering

[One frame](../../shaders/traveler_receiver.inc) describes the 123 × 91 × 37 mm
rounded housing in the [geometry](../../engine/traveler.cpp) and
[shader](../../shaders/traveler.frag). An oriented box intersection
attenuates the direct sunlight on the cloth. Short chords approximate
the rolled edges. The moving blade blocks the direct light on the metal,
sleeve and canted aerial. They retain light from the cabin and sky.
The side openings have relief in the material. The plug, loop, ferrule,
rubber pad, antenna collar and domed tip have their own geometry.
The pad extends into the curved cloth. A 10 mm grid of vertical rays
through its underside found roughly 3–9 mm of exposed rubber.

Check 280 × 190 pixels from (1640,782) at 130.967 s. A broad highlight
on the stem was turning into a double bright edge through the wearable
lens. [Measurements of black coatings](https://lirias.kuleuven.be/bitstream/123456789/218986/1/CIE_BRDF%2Band%2Bgloss%2Bmeasurements.pdf)
motivate separating body return and directional gloss. Give the
rubber more diffuse fill and concentrate the direct reflection toward
grazing incidence using a fifth-power Fresnel approximation. The
coefficients are estimates from the clip.

## Moving samples

[The check](receiver.py) projects fixed approximate surface points at
4 px spacing in the reference head pose with the same rolling readout
for both renders. Regions overlap and include silhouettes. Keep only
valid three-frame observations outside the publisher's overlays.
Compare 930 frames of revision `850d18f` with the felt change against the
same build with the receiver. Measure native Y′ mean absolute error,
error in the first difference and correlation of signed darkening
relative to the two neighbouring frames.

| Region | Samples | Y′ MAE | Change MAE | Pulse correlation |
| --- | ---: | ---: | ---: | ---: |
| Housing | 554,304 | 28.32 → 20.74 | 7.71 → 7.26 | .115 → .229 |
| Side | 124,446 | 36.52 → 21.60 | 8.77 → 8.46 | .036 → .370 |
| Front | 94,206 | 32.05 → 23.15 | 6.87 → 4.97 | .020 → .050 |
| Aerial | 208,978 | 20.40 → 16.14 | 7.28 → 6.30 | .121 → .143 |
| Lead | 68,973 | 42.77 → 36.70 | 12.44 → 12.65 | .051 → .112 |
| Pad | 42,053 | 40.92 → 20.17 | 6.27 → 6.40 | .361 → .204 |

Omit the 130–133 and 135–138 s material tests and their boundary
neighbours. Housing Y′ error still fell from 28.58 to 20.95, aerial
error from 21.93 to 17.18. Of 2,061 side samples with pilot darkening
above 25 codes, 35.6% darkened by over 15 in the render, up from 3.6%.
The same fraction on the pad fell from 51.9 to 37.3%. Occlusion, high
contrast edges, reflections and compression also cause such pulses.
The power lead remains too smooth in profile. The front has two dim
indicator lenses and misses the intermittent flashes in the recording.

Across the whole movie the [comparison](compare.py) gave RGB MAE
9.652 → 9.609, PSNR 23.75 → 23.84 dB and temporal Y error 4.055 → 4.037.
Pixels within eight on all channels changed from 46.04% to 46.02%.

On a Radeon 780M the cabin pass averaged .290 → .296 ms with glasses
and .319 → .337 ms in the clean view. Each pair averages two runs in
A–B–B–A order with 96 warm-up and 96 measured frames. Whole-frame
medians with glasses varied by .35 ms over those runs. Follow the
[export steps](sunlight.md#reproduce) for both builds, then run

```sh
python3 -m research.traveler.receiver pilot.mp4 before.mp4 after.mp4
build/traveler-timing 1920 520 96 1
build/traveler-timing 1920 520 96 0
```

## Recovering the assembly and its four lamps

At 136.133–136.300 s in the pilot video, inspect the 376 × 224 crop
from (1544,728). The first lamp peaks every third frame as a propeller
shadow sweeps across the case. Other views reveal three more lamps.
The [GDL 50 outline](https://static.garmin.com/pumac/190-02087-10_03.pdf#page=32)
gives a useful comparison at 123.8 × 86.7 mm with a folding antenna.
[Table 2-6](https://static.garmin.com/pumac/190-02087-10_03.pdf#page=19)
describes the auto-dimming status lamps. The recording leaves the exact
device, hinge and cable construction uncertain.

Following the conditioning problem in [D'Urso et al. (2026)](https://arxiv.org/abs/2612.18375),
check the edges independently before fitting dimensions. Project eight
horizontal profiles across the aerial and fit opposite gradient peaks
27–45 pixels apart. At one station freeing the depth improved median
error on withheld views from 4.76 to 3.31 px, but placed the aerial at
1.91 m and the front join at 1.07 m. Keep the camera and the earlier
blade survey fixed. Fit the seam, crown, openings, lamp pitch, hinge,
aerial and foot together, constraining support against the real mesh.
The new case measures 123.8 × 88.4 × 36.8 mm. Including the aerial it
reaches 100 mm, taller than the 85.7 mm comparison device. At 2 and
6 s into the approach the seam still shifts left by about 13 and 11 px.

The mesh and shadow rays share a hinge, blade and plug in the same local
basis. A continuous sleeve wraps around the bend and ferrule. Of 88 rays
through the mounting pad all met the [felt](loft_normals.md), with
3.8–9.2 mm of rubber exposed. Separate the reflected sky from direct sun
on the turned shell and recessed plate. On 67 fitting samples with over
60% predicted blade coverage the socket darkened to median Y′ 79,
previously 96, against 78 in the recording. On 226 such samples across
the upper roll the median rose from 133 to 164 against 166.

### Camera response

[Measure the light pipes](lightpipes.py) relative to the high-contrast
join of the metal and smoked front. Use the brightest green or blue
channel sample near each aperture. Fit only on even whole seconds of
the 31 s approach. The apparent frequency at 30 Hz is 10.036 Hz.
Searching aliases with the measured scan delay gives one plausible
drive at 469.959 Hz and 33.1% duty. The recording cannot uniquely
identify the oscillator. The normalized pulse fit on 170 green lamp
samples correlated at .901 and predicted 108 odd-second samples at .875.

Like [ISET-LFM (2026)](https://library.imaging.org/ei/articles/38/16/AVM-105),
integrate pulse energy during exposure. Each lamp in F4 sees the
actual row timing and .31 ms shutter. The clean view gets the steady
mean. The four lenses, retainers and printed symbols have a common
13.95 mm pitch on the face. On odd-second views matched in all three
movies the first lamp's peak channel error fell from 104 to 30 codes.
Correlations left to right with the new renders were .850, .745,
.972 and .957 on 61, 43, 26 and 13 samples. The last two often
leave the frame.

```sh
python3 -m research.traveler.lightpipes pilot.mp4 before.mp4 after.mp4
```

### Native check

Compare `de297ac` and `8a7591f` at 1920 × 1080 with the same poses,
12 initial draws and continuous 30 Hz playback. Read the framebuffer
before encoding for all 783 frames where the original [class map](gaps.md)
shows the receiver below row 600. Include each native pixel of those
4 × 4 cells outside publisher graphics. Compare first differences of Y′
at the same coordinates on consecutive frames within each second.
The compressed baseline gave RGB MAE 29.38. The table uses uncompressed
game samples on both sides.

| Sample | Pixels | RGB MAE | Change MAE |
| --- | ---: | ---: | ---: |
| Receiver and lead | 8,928,368 | 29.32 → 22.13 | 20.99 → 17.51 |
| Odd seconds | 4,221,600 | 29.27 → 21.89 | 21.24 → 17.80 |
| Interior | 5,687,056 | 26.47 → 19.28 | 18.43 → 14.89 |
| Boundary | 3,241,312 | 34.32 → 27.15 | 25.49 → 22.11 |
| Including 12 px around it | 13,355,648 | 25.93 → 21.04 | 19.28 → 16.98 |

Repeating with camera track `db81fda` lowered RGB MAE from 29.27 to
21.94 and temporal error from 20.97 to 17.44. The moving probes above
still show limitations. In odd seconds the lead improved from 41.51
to 33.13 Y′ error but retains a cleaner profile than the recording.
Aerial Y′ error improved from 18.63 to 17.26 while its first-difference
error rose from 7.28 to 7.64. On the 780M the cabin pass in the same
A–B–B–A test averaged .305 → .319 ms in F4 and .338 → .333 ms clean.
Whole-frame medians varied by .48 ms in F4.

## Fitting the covered face and the foot

The [installation drawing, A-1](https://static.garmin.com/pumac/190-02087-10_03.pdf#page=32)
gives an 86.7 mm housing length. [Figures 1 and 5 and section 3.3.2](https://static.garmin.com/pumac/190-02087-02_B.pdf#page=9)
show a tapered hinge fairing, a blade folding across the back and an
anti-slip pad. Use these as shape priors. As discussed in
[Kouros et al., WACV 2026](https://openaccess.thecvf.com/content/WACV2026/papers/Kouros_Spec-Gloss_Surfels_and_Normal-Diffuse_Priors_for_Relightable_Glossy_Objects_WACV_2026_paper.pdf),
specular structure can leave multiple plausible combinations of shape
and illumination. Separate the silhouette and active lamps from the
glints before estimating the surface response.

With the `8f30ae4` camera fixed, measure the negative horizontal Y′
gradient across the silver to black seam at 3 mm intervals from 3 to
24 mm below the lid. Use a 4 px difference after a one-pixel Gaussian
and reject contrast below 50. Also measure the rear, crown and front
edges and centroids of isolated lamp pulses. Fit one rigid pose, shell
dimensions and light pipe spacing on even seconds, regularized by the
outline and mat height. Keep the 123.8 mm width. This gives 86.69 mm
length, 36.24 mm height and 13.97 mm lamp pitch. On odd seconds the
median horizontal seam error fell from 2.53 to 1.57 px. Over 78 matched
lit apertures the horizontal median fell from 4.21 to 1.41 px and the
vertical median from 1.41 to 1.07 px. Vertical p90 rose from 2.46 to
2.82 px. The large early head turns still leave errors near 10 px.

The light pipes and printing sit behind an estimated 1.05 mm clear
cover of index 1.49. Trace the refracted view ray inside the cover
and shade the printing with cabin fill and any direct beam. The
case, cable sleeve, crimp and folding blade use the moving propeller
shadow. Reflected light on the crimp comes mostly from the upper
window. Project the rubber and cable onto the felt triangles once
during assembly for the existing [pile coverage](pile.md) model.
All 99 rays on an 11 × 9 grid over the pad footprint meet the deck,
with a gap of 4.75–9.15 mm between the case and the deck mesh.

Compare `8f30ae4` and `365b066` on all 930 native 1080p30 poses
before encoding. Use the same four [capture windows](compass.md#native-image-and-gpu-checks)
and label 12 below row 552 in the original [class map](gaps.cpp).
790 frames contribute after exclusions. Change MAE measures the first
difference of Y′ residuals at the same native pixels on adjacent frames.

| Sample | Pixels | RGB MAE | RGB RMS | Change MAE |
|---|---:|---:|---:|---:|
| Receiver | 9,362,864 | 22.27 → 19.61 | 36.45 → 31.77 | 18.19 → 16.56 |
| Odd seconds | 4,408,640 | 22.20 → 19.42 | 36.19 → 31.34 | 18.45 → 16.60 |
| Including 16 px around it | 15,199,200 | 19.00 → 16.92 | 32.43 → 28.19 | 15.91 → 14.54 |

Inspect 256 × 244 from (1664,748) at 131 s and 244 × 208 from
(1676,872) at 142 s. The same receiver mask on single game captures at 13 s and
24 s gave RGB MAE 37.90 / 37.20 in `56196c0`, 37.85 / 37.20 in
`118a3ce` and 16.75 / 16.91 here. On overlapping [moving probes](receiver.py)
in the 930 receiver crops, face pulse correlation rose from
.207 to .431 and the lead Y′ MAE fell from 32.46 to 29.15. Base Y′
MAE rose from 17.86 to 18.23. The wire bend, hinge and rubber thickness
remain estimates. On a Radeon 780M, alternating the two builds in
A–B–B–A order over 192 matched poses gave median cabin times .393 →
.395 ms recorded and .407 → .410 ms clean. The mesh grew by 195
vertices and 336 triangles. The additional material tests run only
on the relevant surfaces.
