# Moving crown silhouettes

The [directional atlas](stands.md) already compensates the alpha threshold
at each mip. [Castaño's area test](https://www.ludicon.com/castano/blog/articles/computing-alpha-mipmaps/)
explains why this helps the total area. A single binary decision at the
pixel centre can still alternate between a dark leader and bright snow
when the leader covers a fraction of that pixel. There is also a sampling
problem across thin crowns. [The common mip](succession.md) tracks the
coarser vertical scale, so the horizontal footprint can cover several
texels.

## What changed

* Evaluate the dominant view at the centres of two lateral half-pixels.
  The projected derivative along the atlas right vector sets the spacing.
  Clamp both samples to the tile and weight the material by occupancy.
  This borrows the line sampling idea from
  [Feline](https://www.graphicon.ru/oldgr/library/siggraph/99/papers/mccormac/mccormac.pdf).
  There is one extra surface lookup on multi-view crowns. Tiny projections
  retain their single lookup.
* Keep the angular area correction. Estimate coverage around that pivot
  with a smooth ramp. Below its lower bound discard to avoid leaving a
  nearly invisible depth occluder. If the first surviving weight is
  `a = .16`, the interval above the pivot is `(1+a)/(1-a)` times the
  interval below. This preserves the integral of a hard threshold for a
  locally uniform distribution of mask values. Early rejection in the
  second and third views uses the lower bound.
* Comparing centre masks to 16 subpixel samples of individual crowns gave
  a narrower transition for tiny projections. The selected lower widths
  of .11 to .135 include a compromise for overlapping trees. A wider ramp
  reduced single-frame noise but also softened the temporal result and
  brightened gaps. Use half the width for jittered observations that
  [accumulate over time](https://behindthepixels.io/assets/files/TemporalAA.pdf).
* Blend linear radiance with [Vulkan dual-source blending](https://docs.vulkan.org/spec/latest/chapters/framebuffer.html).
  The second source carries coverage. The first retains the winning
  surface's axial distance in HDR alpha for reprojection. Ordinary RGB
  blending left the background distance even beneath opaque needles.
  At the quarry shoreline this raised temporal error from 3.0 to 4.7
  luma levels. The optional device feature adds one fragment variant.
  Forcing it off on the 780M retained the original submission order and
  reproduced both 12-frame quarry sequences byte for byte.
* Blending the nearest tree before the next tree lets the foreground
  depth hide the rear canopy. This left bright ground in the gaps. Use
  distant pages and rows first and retain depth testing and writes.
  This approximates the order within each page. Crossing branches and
  differently ordered records can still occlude one another too early.
  [Hashed alpha testing](https://research.nvidia.com/labs/rtr/publication/wyman2019improved/)
  would retain a noisy binary sample. A [layered visibility buffer](https://advances.realtimerendering.com/s2025/content/Strand%20Hair%20in%20IJGC%20-%20Final%20Slides%20%28Post-Conference%29.pdf#page=32)
  could retain more depth layers at additional storage and resolve cost.
  This implementation reuses the visible groups, draw and attachments.

## Observations

In the [May 2025 Oldedalen view from Hoven by Ximonic](https://commons.wikimedia.org/wiki/File:Oldedalen_from_Hoven,_Stryn,_Vestland,_Norway,_2025_May.jpg),
neighbouring tips usually merge into small groups. In the native 640 × 440
sunlit crop at (1050, 1790), 1.65 dark and 1.54 bright isolated extrema
occurred per thousand pixels. In the shaded stand at (140, 2450) those
counts fell to 0 and .05. Count a centre more than 16 display luma codes
above or below all four direct neighbours. Lighting, lens, terrain and
scale affect this count. The photographs give context for the character
of these edges.

| First frame, dark / bright per thousand | 56196c0 | 118a3ce | 1b8c50c | Revised | 16 samples |
|---|---:|---:|---:|---:|---:|
| Quarry fringe | .96 / 2.75 | .94 / 2.62 | 4.13 / 5.09 | 2.10 / 3.66 | .78 / 1.69 |
| Snow gully | 1.33 / 2.02 | 1.20 / 1.88 | 4.85 / 6.08 | 2.73 / 4.18 | .61 / 1.10 |

The older scenes have different crown shapes and lighting. The controlled
comparison starts at 1b8c50c. A quarry render at four times the width and
height, resampled to native, gave 1.20 / 3.38. Higher render resolution
also changes mip, mesh and terrain detail. For the motion comparison
keep resolution and footprint fixed. Integrate the baseline at a 4 × 4
grid of offsets with reconstruction disabled. Each offset at the same
pose advances the existing stochastic view phase. Average display samples
to measure the delivered image, including the nonlinear display transfer.

Each translation test has 12 frames at 24 Hz, 36 m/s forward and 10 m/s sideways.
[coverage.py](coverage.py) measures luma error with respect to the grid.
Motion is the standard deviation of the change in that error after
backwards optical flow from the reference frames. Flow errors at
occlusions and detail outside the canopy also affect the score.

| View | Single-frame error σ | Error over 24 codes | Motion | Motion with temporal resolve |
|---|---:|---:|---:|---:|
| Quarry 5.75° | 8.28 → 5.67 | 2.86 → .90% | 7.58 → 3.59 | 3.03 → 2.57 |
| Shoreline in that view | 5.30 → 3.86 | 1.12 → .37% | 6.47 → 3.27 | 2.57 → 2.23 |
| Gully 13.55° | 7.36 → 5.97 | 1.55 → .89% | 10.46 → 8.14 | 4.72 → 4.55 |
| Rim 3.9° | 7.70 → 5.14 | 2.39 → .77% | 9.97 → 5.57 | 3.85 → 3.47 |
| Slope 22° | 11.75 → 10.03 | 6.04 → 3.86% | 14.98 → 12.45 | 5.38 → 5.08 |

Temporal reconstruction already removes much of the noise. After this
step, spatial error σ on the quarry rose from 3.84 to 3.89. At the
gully it stayed at 4.88. The quarry's high-frequency RMS relative to
the reference went from 1.42 to 1.19 for single frames and .95 to .93
with reconstruction. Some residual flicker and softness remain.

The 72-frame, sixfold zoom test warps each uncompressed frame about the
optical centre by the exact ratio of consecutive focal lengths with
bicubic interpolation. In the central 720 × 460, mean absolute luma
change dropped from 8.22 to 7.61 for single frames and from 2.55 to 2.45
with temporal resolve. The peak change in average luma with resolve
barely moved, .922 to .930.

At 1920 × 1080 the actual route 1 cockpit at 4 s changed by .044 display
codes per channel without glasses and .216 with glasses. In the 12-frame
`dense` flight using the glasses sensor, the high-frequency RMS changed
from 7.13 to 7.09 in a 630 × 340 crop at (880, 320). Warping the images
by the baseline motion field gave a frame difference σ of 2.89 → 2.78.
These checks use the same forest in both camera modes.

## GPU cost

For later measurements on the denser coastal survey, see the
[current-frame occlusion checks](occlusion.md).

The extra lateral sample and back-to-front overdraw increase cost. The
table pools three 48-frame pairs for the quarry and dense flights and
two for the gully on the shared Radeon 780M with Vulkan validation.
Projection time is the last forest timestamp from `crown-flight`. The final frame
timestamp follows resolve and precedes readback. Clocks vary between
runs. These are development-machine measurements.

| Scene | Median projection ms | 95th percentile ms | Median frame ms |
|---|---:|---:|---:|
| Quarry 940 × 553 | 1.434 → 1.534 | 1.805 → 1.940 | 4.36 → 4.44 |
| Gully 345 × 564 | .599 → .672 | .938 → .989 | 2.75 → 2.84 |
| Dense 1920 × 1080 | 3.608 → 3.986 | 4.616 → 5.004 | 17.88 → 18.85 |

Reversing only rows inside each page saved little time at the quarry
and raised shoreline motion error from 3.27 to 3.49. Moving the texture
footprint calculation into extra interpolators gave mixed timing results
between the quarry and the dense flight. Neither trial is enabled.

## Reproduction

Build the same [flight harness](approach.cpp) in each tree. For the earlier
renderer copy just `approach.cpp` into a checkout of 1b8c50c. Record
`grid4` with that renderer. Repeat `raw` and the default temporal run with
both renderers, saving the second pair as `new-raw` and `new-taa`.

```sh
make -s -j2 -f Makefile -f research/branches/atlas/lab.mk build/crown-flight
mkdir -p .cache
export EF3_OUTCROP=8
build/crown-flight .cache/grid.rgba quarry 12 grid4
build/crown-flight .cache/raw.rgba quarry 12 raw
build/crown-flight .cache/taa.rgba quarry 12
python3 research/branches/atlas/coverage.py quarry .cache/grid.rgba \
  .cache/raw.rgba .cache/new-raw.rgba .cache/taa.rgba .cache/new-taa.rgba
tools/validate build/crown-flight /dev/null dense 48
build/crown-flight .cache/glasses.rgba dense 12 glasses
build/crown-flight .cache/zoom.rgba zoom 72
```

The other camera names are `gully`, `rim` and `slope`. The `shore` analysis
reuses the quarry recordings. The script needs NumPy and OpenCV.
