# What survives the 1080p recording?

In the [Grumman approach](https://youtu.be/SvJ_o_QdmI0?t=118) the black
window seal has a bright lip. Its colour spreads several times farther
than its luminance step. The dial moves against the sky while the narrow
metal rim catches light. A single resolution loss cannot explain all three.

## F4 signal

In `7a6a1a8` the extra corner rolloff applied to the wide rig. A broad
internal reflection only triggered at high exposed luminance. At Kerrville,
the more evident changes were independent noise after the response curve
and more temporal error. The shadow noise used a reversed GLSL smoothstep
with undefined results. The delivered picture still retained 70% full-rate
chroma per pixel.

* [PPISP](https://research.nvidia.com/labs/sil/projects/ppisp/) separates
  fixed camera properties and per-frame controls. Keep the existing meter
  and channel response. In [the lens](../../shaders/glasses.comp),
  combine the footprint with the existing linear 3, 7 and 21 px guides.
  The weights sum to one. Inward samples supply a wavelength-dependent
  tail across backlit edges. Motion and defocus attenuate it. The broad
  reflection remains a separate approximation. The spatial treatment of
  scatter follows [Talvala et al.](https://graphics.stanford.edu/papers/glare_removal/).
* [MOD-ISP §S2.4](https://arxiv.org/html/2612.18891v1) motivates local
  contrast and gated sharpening. [Development](../../shaders/camera_delivery.glsl)
  distinguishes broad shadows from dark rims beside a bright window using
  the arithmetic and geometric means. A rational falloff avoids reversals
  in the shadow lift. The shot plus read variance model of
  [Brooks et al.](https://openaccess.thecvf.com/content_CVPR_2019/papers/Brooks_Unprocessing_Images_for_Learned_Raw_Denoising_CVPR_2019_paper.pdf)
  discounts weak detail. Coherent transitions and isolated bright returns
  compete for the available headroom. There is no added grain.
* Recover colour differences over wider support, limiting transfer across
  hue changes. Store one quantized Cb/Cr pair per 2 × 2 pixels. Predict
  luma with quarter-pixel motion and attenuate small, trustworthy residuals.
  Use the 15 AC modes' summed energy from the 4 × 4 residual moments to
  coarsen quantization in busy tiles. Scale motion masking to a 30 Hz
  interval. This approximates losses inspired by
  [AVC prediction](https://www.itu.int/rec/T-REC-H.264/en) and
  [x264's activity measure](https://github.com/mirror/x264/blob/master/encoder/ratecontrol.c#L323).
  It preserves display cadence and produces no bitstream.

## Native comparison

Use the local 1920 × 1080, 30 Hz BT.709 video. Its processing includes
online transcoding. All values characterize the delivered image, with
no access to raw sensor data or proprietary settings. Decode 18 frames
from 131.000 s. The game warms up at the starting pose before export.
Compare the same measured poses, without registration. Exclude only the
[three publisher labels](../traveler/compare.py). The shutter/projection
change `b928e01` was also tested on the new signal in game and reproduced
these rounded motion results. Other scene and camera changes are separate.

| Motion sample | Y′ / R′−Y′ / B′−Y′ widths, px | Max rise / overshoot | Y′ p1 / 50 / 99 | ≥240 | RGB / ΔY′ MAE |
|---|---:|---:|---:|---:|---:|
| Video | 4.41 / 14.42 / 12.12 | 30.9% / 12.3% | 14.4 / 156.1 / 245.0 | 1.71% | — |
| 56196c0 | 3.15 / 4.95 / 5.17 | 37.4% / 6.8% | 25.0 / 153.2 / 237.5 | 0.87% | 9.322 / 4.075 |
| 118a3ce | 3.14 / 4.95 / 5.17 | 37.4% / 6.8% | 25.2 / 153.2 / 237.6 | 0.87% | 9.326 / 4.126 |
| New signal | 4.40 / 12.85 / 9.84 | 32.3% / 14.8% | 16.0 / 153.6 / 244.0 | 1.44% | 9.079 / 3.952 |

[The measurement](delivery.py) stacks 43-pixel vertical scans through
the upper seal. Align by steepest rise, reject unstable plateaus and
measure the first 10–90% crossing of the median profile. The video
supplied 7,110 accepted profiles. Levels sample every third row and column.
Errors use all supported pixels in 8-bit units. ΔY′ compares adjacent-frame
changes. Six fit stills give RGB MAE 10.223, 10.224, 10.232 for the three
renders. The other eight give 10.072, 10.074, 10.031. The principal
difference is in edge structure and motion, with little change to still
error. Geometry and lighting also affect these scores.

Across the burst the median standard deviation after subtracting a
one-pixel-sigma Gaussian was as follows.

| Crop | Sky | Turf | Coaming | Dial | Rim p99 Y′ |
|---|---:|---:|---:|---:|---:|
| Video | 0.23 | 0.62 | 2.61 | 1.36 | 238 |
| 56196c0 | 0.23 | 0.96 | 2.73 | 2.03 | 207 |
| 118a3ce | 0.23 | 0.98 | 2.76 | 2.17 | 207 |
| New signal | 0.17 | 0.70 | 2.45 | 1.81 | 213 |

The sky now has too little fine variation and the dial still has too much.
The last column measures the rim directly on the original luma. Its moving
glint stays dimmer than the real one. A missing specular return needs
light from the scene. The camera cannot place one on a particular bracket.

## Other flight and cost

Hold the wide projection fixed at `b928e01` and compare the old and new
signal on 12 moving cockpit frames. Median gauge Y′ rose from 27.4 to
35.2, with pixels below 3 dropping from 2.49% to 0.04% in that crop.
Fine contrast on the gauges fell from 2.82 to 2.34 and the mountain crop
changed from 4.70 to 4.74. The brighter shoulder costs some sunlit cloud
detail. Full-frame pixels above 250 rose from 0.32% to 2.21%, including
0.68% at white. This separate check has no matched reference flight.

Alternating stock, new, new, stock on a Radeon 780M (RADV, 1080p,
96 warmup plus 72 measured frames per run) gave mean resolve times of
2.319, 2.251, 2.428 and 2.238 ms. This includes history, glare and
playback. The change averaged +0.061 ms, smaller than the run spread.
The new signal adds 128 bytes of shared storage per 8 × 8 workgroup,
with no extra passes, barriers or textures. This comparison isolated
the signal change on `118a3ce`.

[The GPU check](delivery_check.cpp) sweeps 145 neutral irradiances at
both compression endpoints on both lenses, including partial workgroups
and cuts from white to black. Under Vulkan validation, the largest
reversal and channel spread were both zero codes, black was 0 and
white was 255.

## Reproduce

Run from the root with a local reference movie in `SOURCE`, FFmpeg,
Python, OpenCV and NumPy. Keep each revision's captures in a separate
directory. Supply multiple directories or movies to compare revisions.

```sh
make -f Makefile -f research/optics/quality.mk -f research/traveler/lab.mk \
    build/fly build/delivery-check build/traveler-timing
tools/validate build/delivery-check
build/traveler-timing 1920 390 72 1

dir=.cache/signal
mkdir -p "$dir"
for s in 118 124 131 134 137 142 126 127 129 133 135 136 138 148
do
    build/fly --airfield --glasses --start "$((s-118))" --size 1920x1080 \
        --capture "$dir/f$s.png"
done
build/fly --airfield --glasses --start 13 --size 1920x1080 \
    --film "$dir/approach.mkv" --fps 30 --seconds .6 --mute
build/fly --single --route 1 --mount cockpit --glasses --start 4 --size 1920x1080 \
    --film "$dir/flight.mkv" --fps 30 --seconds .4 --mute
python3 -m research.optics.delivery "$SOURCE" --motion "$dir/approach.mkv" \
    --stills "$dir" --flight "$dir/flight.mkv"
```
