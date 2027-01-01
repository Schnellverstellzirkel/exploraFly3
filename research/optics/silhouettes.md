# A moving foreground during F4 readout

The right compass support in the [pilot's video](https://youtu.be/SvJ_o_QdmI0?t=131)
has a single dark edge. In a controlled turn through the same view in
the game, a second edge appeared on the side toward which the background
was moving. Thin members sometimes disappeared when turning the other way.
The [motion equations](readout.md) predict a displacement for any
given ray and range. At an occlusion the range itself is in question.

## What changed

[Seiskari et al.](https://arxiv.org/abs/2403.13327) describe projected
motion during camera readout. [Liu et al.](https://research.nvidia.com/labs/rtr/publication/liu2025splatting/)
show how forward projection handles visibility changes between samples.
We keep a single HDR history and evaluate the two competing rigid
projections by backward lookup. As in the
[FidelityFX defocus algorithm](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/depth-of-field/),
the bound on near blur is useful before the centre tap sees the foreground.

* The existing dilated half-float [guide](../../shaders/optics_bloom.comp)
  also retains proximity for a sharp body. The marker is inverse metres
  divided by 256, capped at 1/64, below the 0.05 pixel aperture gate.
  At 2 m this gives exactly 1/512. The query gate is 2⁻¹⁴, the smallest
  positive normal half. Only signed body ranges participate. The propeller
  and analytic coverage retain their separate timing.
* In [glasses.comp](../../shaders/glasses.comp) a world pixel near a
  possible body first estimates its range from that guide. For larger
  discs invert the radius law, using a straight segment through the wide
  lens transition. If the world lookup already struck the aircraft,
  use the actual body distance. Evaluate the projected body at the
  same row time. A nearer signed hit takes precedence. If the world
  query hit the body and the body has moved away, fill from the
  exposed ray. Where both see background, overlapping foreground
  discs follow the body while sharp world detail follows the world.
* Integrate a single front surface with a centre and eight bilinear
  taps. A disk with the chosen quadrature has variance 20 R² / 81 per
  axis. A bilinear tap at phase t contributes t(1 − t) source pixels
  squared. Averaging over phase gives 1/6. Subtract the corresponding
  mean variance in delivered pixels before placing the ring. At mixed
  depths keep the discrete colour and depth pairs for coverage.

The guide selects a trial range, never a visible object by itself.
Its max filter, half precision and bilinear interpolation make this
range approximate. A single layer cannot identify all disoccluded
colours. Intersecting close exterior objects and multiple foregrounds
in the same footprint remain ambiguous. Restricting disc overlap to
signed coverage in a 2 × 2 neighbourhood missed the outer part of the
aperture, raising rod error from 0.06 to 0.38 px in a yaw test.

## Controlled motion

[silhouettes.cpp](silhouettes.cpp) renders a grey foreground and a bright
distant background through the actual F4 path. Reproject a point in the
old aircraft and camera coordinate systems to predict the shift. Isolate
readout by holding the mid-exposure picture still, suppressing the
history weight and setting shutter duration to zero. The chart uses
infinite focus on the wide lens. The interactive rig focuses at one metre.
At 30 Hz exercise both signs of yaw from 10 to 80°/s in steps of 10,
including stress rates, and lateral eye translations up to 0.84 m/s.

Each entry averages 128 trials. The first pair is absolute displacement
error on the half-height crossings at 0.185, 0.48, 0.97 and 2 m. The
second is the same error on the dark ridge of a 1, 2, 4 or 8 px rod at
0.48 m. All values are native pixels. The two sides of the chart see
opposite scan times.

| Motion | Rectified step | Rectified rod | Wide step | Wide rod |
|---|---:|---:|---:|---:|
| 0 Aircraft yaw, eye fixed to body | .002 → .002 | 1.699 → .040 | 1.218 → .075 | 2.769 → .066 |
| 1 Aircraft yaw, compensating head turn | 1.154 → .086 | 2.286 → .049 | 1.219 → .076 | 2.398 → .057 |
| 2 Head turn | .161 → .086 | .091 → .074 | .012 → .011 | .019 → .019 |
| 3 Lateral translation | .961 → .158 | 2.398 → .058 | .846 → .066 | 2.216 → .050 |

180 of 1,024 rod observations previously fell below a quarter of the
stationary peak contrast. All cleared that threshold after the change.

In the Traveler I held the relative eye and aircraft attitude from
approach second 13 and rotated both about the vertical at ±15°/s for
19 exposures in each direction. The right compass bracket should stay
fixed. In the 45 × 16 crop starting at (1855, 46), consecutive Y′
differences fell from 2.89 to 1.57 and 3.87 to 1.67 codes. The dark
ridge moved 2.02 px between the two turn directions before and 0.44 px
after. In the [Wyvern replay](readout.md#reproduction) the turn past
the wing and the bank both retain thin strips of metal against the sky
and ground. Epipolar p90 changed from 1.010 to 1.025 px in the wing
glance, .441 to .465 at the panel and .639 to .647 in the bank. This
check uses the centred camera matrices. The unaided still was identical.

## Native pilot comparison

The two engine exports use `6863600` and the same scene with the
new aperture and readout. Compare all 930 moving 1920 × 1080 frames
against [118–149 s](https://youtu.be/SvJ_o_QdmI0?t=118) without image
registration. The trial set sampled frames 12–22 and 63–73 within
each 90-frame block. Seconds 1, 4, … 28 stayed out of those trials.
Diagnostics and previous geometric fits used the entire film.

| Frames | RGB MAE | PSNR, dB | Temporal Y′ MAE |
|---|---:|---:|---:|
| All 930 | 7.0068 → 7.0052 | 26.798 → 26.808 | 3.5374 → 3.5295 |
| 300 withheld | 6.9781 → 6.9767 | 26.730 → 26.739 | 3.6652 → 3.6584 |
| 240 [camera checks](../traveler/compare.py) | 6.7262 → 6.7284 | 27.280 → 27.279 | 3.7110 → 3.7086 |

For a second measurement I took 41-sample perpendicular profiles at
4 px [cabin mask](../traveler/gaps.md) boundaries, every third cell
along each axis. Reject publisher graphics and require steps over
38 Y′ codes in the same direction with stable outer plateaus. Freeze
the 416,762 accepted profiles from the earlier integrated film. Over
the central 17 pixels Y′ MAE fell 12.424 → 12.382. The receiver edge
improved 18.37 → 17.24, while the compass edge rose 21.70 → 21.80.
Median absolute error in 20–80% rise width fell .382 → .367 px.
The overall improvement is small on the relatively gentle recording.

The independent [registered profile test](edge_motion.md) gives mean
Y′ error 3.73 → 3.85. Upper seal width improved 2.39 → 2.49 px against
2.55, compass rim 1.93 → 1.86 against 1.25. The post became too soft,
2.59 → 2.74 against 2.56. Median profile variation at 3–9 px/frame
fell 1.82% → 1.68% against 2.32%. Dynamic variation is still low.

At seconds 13 and 24, RGB MAE in the upper 320 × 202 right corner
was 17.80 and 25.09 in `56196c0`, 17.81 and 25.09 in `118a3ce`.
The new video pair measured 16.19 → 16.27 and 14.94 → 14.94. Other
changes separate those historical stills and the continuous exports.

On a shared Radeon 780M the mean 1080p resolve time was 2.485 → 2.320 ms.
This alternated pairs of shader sets in ABBA order over frames 400–523,
then replayed the same sequence with the assignments reversed. The
single-surface branch avoids most of the former per-tap depth tests.
There is no extra texture, pass or history.

```sh
make -f Makefile -f research/optics/quality.mk -f research/optics/readout.mk \
    build/silhouette-check build/readout build/delivery-check build/solar-check
tools/validate build/silhouette-check
tools/validate build/readout
tools/validate build/delivery-check
tools/validate build/solar-check
python3 research/optics/edge_motion.py "$pilot" "$before" "$after"
python3 research/traveler/compare.py "$pilot" "$after"
```
