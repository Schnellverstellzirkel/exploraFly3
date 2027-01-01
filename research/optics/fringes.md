# Colour at a resolved edge

The [pilot's glasses](https://youtu.be/SvJ_o_QdmI0?t=131) show a violet line
inside the compass rim. At the bottom of the view a bright metal lip
also borders a dark surface. That line is mostly blue. In the previous
camera both could turn vivid magenta as the head moved.

## What the camera can recover

[Lee et al.](https://arxiv.org/abs/2607.05837) simulate aperture blur in
linear light before digital processing. [Eboli](https://www.ipol.im/pub/art/2023/443/article.pdf)
describes matching the width and location of colour edges to the green
channel. [Lu et al.](https://arxiv.org/abs/2511.12066) isolate fringe
colour from scene colour. Our renderer already knows which contribution
comes from the lens. [glasses.comp](../../shaders/glasses.comp) can recover
part of that separation without trying to classify painted objects by hue.
This models the delivered image. The recording gives no direct access to
the camera's glass prescription, raw sensor or reconstruction filters.

To separate lens and codec effects, probe 24,400 short edge profiles in
231 frames before colour subsampling. A second survey of 8,007 sections
through strong colour excursions showed that the bright rim samples were
often quite soft, with a median optical variance estimate of 0.24 px².
The receiver and lower lip were sharper at about 0.05 and 0.10 px².
The optical contribution was already large before coding. Applying the
same correction everywhere removed much of the rim colour.

Retain the [lateral and axial footprints](edge_motion.md). The revised
lateral fractions in sensor primaries are .172, .028, .493. The new
maximum leaves at least .15 − .286 × .493 > .008 of the unshifted
guide. Express blur in 1080-line units, using slightly less attenuation
of lateral colour for a circular aperture than for shutter motion.
Under a 1.35 px disc the new neutral lateral luminance term is about
−.029 times the radiance difference, close to the previous −.030.

Let x be the predicted linear RGB displacement magnitude divided by
.82 times the local luminance plus a small floor. Interpolate toward a
corrected footprint with weight x⁴/(1+x⁴), fading the correction out
between variance .099 and .183 px². At maximum correction 40% of the
original separation remains, plus residual lateral fractions .008, .005,
.165 in linear RGB. For a neutral step the lateral contribution to linear
Y is then about +.0016. The retained magnitude x(1−.60w) has slope
1−.60(5w−4w²) ≥ 1/16 at full resolution, where w = x⁴/(1+x⁴).
This avoids a reversal in the intermediate smoothstep version. Only
footprint differences change. Uniform fields give zero displacement.

## Moving checks

[fringes.py](../traveler/fringes.py) counts pixels with B′−G′ over 50
and R′−G′ over 25 in the same decoded images as
[compare.py](../traveler/compare.py). Use the same coarse 4 × 4
geometry labels for every movie. Adjacent parts share some boundaries.
The last row measures absolute change in total count between frames.

| Mean per frame | Pilot | 882e3a8 | 26b2451 | dd911c5 |
|---|---:|---:|---:|---:|
| Compass and seal | 221.4 | 219.8 | 164.4 | 210.9 |
| Receiver | 47.1 | 327.3 | 6.9 | 26.4 |
| Lip and panel | 0.0 | 542.8 | 13.8 | 1.1 |
| Cowl joint | 0.9 | 84.8 | 0.0 | 0.0 |
| Whole view | 269.4 | 1175.2 | 185.0 | 238.5 |
| Change | 37.7 | 123.5 | 41.0 | 40.7 |

Withhold the middle second of each three-second group from the probes.
These 300 frames give 253.2 / 1209.4 / 192.5 / 255.4 on the whole view.
Full-film results informed later choices, so this is a within-flight
check. Over 930 frames RGB and temporal Y′ MAE changed from
7.0052 / 3.5295 to 6.9954 / 3.5257 then 6.9939 / 3.5266.
The final 300-frame check gives 6.9649 / 3.6545.

On the lower 1225 × 280 crop at (695, 800), RGB MAE at 13 / 24 seconds
was 16.88 / 12.44 in 56196c0 and 16.89 / 12.44 in 118a3ce. These were
single captures. Before and after this camera change, the films give
10.58 / 6.70 and 10.46 / 6.66. At frame 458 a smaller 410 × 70 crop at
(1050, 1010) loses all 108 strong excursions. Its Y′ MAE improves from
20.60 to 20.48 but RGB MAE rises from 21.00 to 21.16.

The independent [signed profile](chromatic.md) uses limited-range
BT.709 samples. Blue excess on the post improves from +2.10 to +3.58
against +3.70. On the inner rim it improves from +23.80 to +27.47,
still short of +36.16. The [cross-camera check](landing_edges.md)
gives blue profile errors of 3.51 → 3.43, 7.39 → 7.28 and 6.41 → 6.36
on Kerrville, Captain and Waco. Y′ errors rise by .01–.02 codes.

Over four 12-frame Olden and Geiranger clips, gauge and mountain
high-pass SD change by less than .05 codes. Unaided Olden and Kerrville
captures match byte for byte. The [moving silhouette checks](silhouettes.md)
keep every rod, with at most .157 px step error. The neutral ramp,
occluded sun, 960 × 540 and 2560 × 1440 validation checks pass.
Alternating the two shaders over 124 pairs on the Radeon 780M gives
2.049 → 2.064 ms mean 1080p resolve. No additional image reads or passes.

Use the [film export and label commands](../traveler/gaps.md) on the
same track and run the [slanted-edge comparisons](landing_edges.md#reproduce).

```sh
python3 research/traveler/fringes.py .cache/classes.bin "$SOURCE" before.mp4 after.mp4
python3 -m research.optics.chromatic "$SOURCE" before.mp4 after.mp4 --pan
```
