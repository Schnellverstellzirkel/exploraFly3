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
