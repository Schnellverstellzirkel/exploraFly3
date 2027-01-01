# F4 resolve throughput

An AMD Radeon 780M with RADV spent 0.69 ms reconstructing a 1080p frame,
0.30 ms rereading it to extract glare, 0.05 ms filtering the guides, 1.04 ms
in optics and development, and 0.26 ms redisplaying the result. These are
96-frame means near Kerrville second 13 on 05ccd7e, continuously rendering.
Film capture changes the cadence and the cost per pass considerably.

## Guide extraction and display

At native recording size the [delivery pass](../../shaders/glasses.comp)
writes the prediction reference and the display together. Separate images
keep instrument overlays out of prediction. A taller display still uses
filtered playback. At native size the reference becomes readable on its
next use.

As in [AMD's tiled reduction](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/single-pass-downsampler/),
keep the current tile's samples in workgroup memory. The [guide](../../shaders/optics_guide.glsl)
uses four bilinear quads at each site of a 480 × 270 grid. On each axis, if the
source spans 4p texels per site with p in {1, 2, 4}, the pair centres at
p and 3p lie inside one 16-texel history tile. Reproduce the FP16 store,
form each quad mean in FP32, compress highlights, then average the four
values. Take the maximum of all 16 aperture bounds. Two barriers and
5 KiB shared memory suffice, with no [assumption about subgroup order](https://docs.vulkan.org/guide/latest/subgroups.html).
Other sizes keep filtered extraction. The regular view keeps its own path.
The renderer uses the same images and fits the existing device limits.

[Texture filtering](https://docs.vulkan.org/spec/latest/chapters/textures.html)
can round differently. In two consecutive 1080p frames at second 13,
844 and 753 of 388,800 RGB guide components differed by at most two
FP16 steps. Aperture bounds matched. An explicit four-fetch mean from
the stored history matched the fused guide and output exactly in both
frames. Subsequent quantization and prediction can propagate a small
difference for many frames.

## Paired measurements

After 12 warm frames, advance at 30 Hz from the cockpit. Feed the same
HDR source and exposure per pose to two cameras with independent
histories. Alternate which path runs first in an ABBA order. Timestamp
each full resolve, excluding metering, readback and the subsequent
per-pixel comparison. Both paths use the same body marker. The table isolates
the two pass changes with 05ccd7e optics, before the aperture revision.
Y′ MAE compares the two raw full-range outputs in 8-bit codes.

| 1920 × 1080 | Frames | Mean ms before → after | p99 ms | Y′ MAE |
|---|---:|---:|---:|---:|
| Kerrville from 0 s | 930 | 2.390 → 1.862 | 2.737 → 2.136 | 0.126 |
| Oldedalen from 4 s | 150 | 2.270 → 1.823 | 2.546 → 2.070 | 0.190 |
| Geiranger from 4 s | 150 | 2.200 → 1.769 | 2.535 → 2.009 | 0.342 |
| Vatnedalsvatnet from 2 s | 120 | 2.405 → 1.930 | 2.691 → 2.169 | 0.225 |

At Kerrville mean Y′ went from 149.12733 to 149.12730. Mean absolute
frame change went from 4.76411 to 4.76412. All four sequences changed
this measure by under 0.00004. At most 0.37% of pixels differed by
more than four in any channel, with a peak of 19 on Geiranger. The
143 × 79, 1366 × 768, 1920 × 1081, 2193 × 1181 and 2560 × 1440
checks were byte-identical. So were 30 regular Kerrville frames and
36 regular Oldedalen frames.

A separate [discrete cosine transform (DCT) change](../../shaders/camera_delivery.glsl) selects
constant transform columns with two coordinate bits. With the revised
aperture in 4e4db87 this alone reduced mean resolve time from 2.004 to
1.873 ms over Kerrville and from 1.989 to 1.885 and 1.975 to 1.890 ms
on the first two Wyvern routes. All 1,230 frames matched byte for byte.
At 143 × 79 it added 0.002 ms. Smaller workgroups and an additional
colour cache gave no consistent benefit.

A repeat run used the aperture and equisolid readout of cb1de76 on
both paths with the same 05ccd7e HDR inputs.
The three changes together took Kerrville from 2.476 to 1.846 ms
(−25.45%) and Geiranger from 2.371 to 1.804 ms (−23.90%). Y′ MAE
was 0.124 and 0.349. With just the DCT change, RADV reported 38 → 34
vector memory instructions and 2,052 → 2,086 vector ALU instructions,
with 64 vector registers and zero spills either way. All 180 frames
from second 13 matched exactly in this test.

## Delivered film

A complete 930-frame H.264 export at the original 05ccd7e aperture took
4.246 ms per resolve before, 3.952 after the pass changes, and 3.996
after the DCT change. These are separate jobs with encoder pacing.
The first included sound. The latter two silent MP4 files were identical.
A second comparison used the cb1de76 optics on both sides. Over two
90-frame silent exports from second 13, the three optimizations together
reduced resolve time from 3.433 to 3.222 ms. The lens and development
pass itself was slightly slower at this cadence (2.043 → 2.085 ms).

The [filmed landing](https://youtu.be/SvJ_o_QdmI0?t=118) comparison
for the full exports held at 7.002 RGB MAE, 26.81 dB and 3.535 temporal Y′ MAE. All five
[median edge widths](edge_motion.md) matched the old render within
0.01 px across the take. Held-out moving profiles changed by 1.95% in both
renders versus 2.42% filmed. Held-out chroma errors rose by 0.058 and 0.032
codes. This optimization leaves the visual gap at the compass rim.

[guide-check](guide_check.cpp) sums the contributing texels on the CPU
and checks the GPU reduction at 2,754 sites across all nine pitch pairs
and both lenses. The [screen test](../discipline/README.md) checks two
frame slots, captures, oversized displays and native BGRA output.

```sh
make -f Makefile -f research/optics/quality.mk -f research/discipline/lab.mk \
    build/fly build/guide-check build/delivery-check build/discipline-screen discipline-spirv
tools/validate build/guide-check
tools/validate build/delivery-check
tools/validate build/discipline-screen
build/fly --film after.mp4 --size 1920x1080 --airfield --start 0 --fps 30 --seconds 31 --glasses --mute
python3 research/traveler/compare.py pilot.mp4 after.mp4
python3 -m research.optics.edge_motion pilot.mp4 before.mp4 after.mp4
```
