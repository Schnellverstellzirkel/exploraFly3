# Hillside crowns

The largest difference at 10–70 pixels per tree was along the contour.
In a 48 px projection the previous atlas retained 94–96% of the occupied
area of a branch mesh and only 43–45% of its silhouette length. In the
game this left dense upright forms, a nearly continuous pale rim and
bright streaks where bare trunks showed through.

## Comparisons in Norway

I examined the original pixels from Ximonic's [Oldedalen view from Hoven,
May 2025](https://commons.wikimedia.org/wiki/File:Oldedalen_from_Hoven,_Stryn,_Vestland,_Norway,_2025_May.jpg).
The 640 × 440 crops starting at (140, 2450) and (1050, 1790) show a
shadowed stand and a sun boundary. Neighbouring leaders break up the
outline and the darkest gaps cluster below locally taller growth.
[Geiranger's cliff face](https://commons.wikimedia.org/wiki/File:Geiranger_fjord,_face_in_the_vertical_cliffs.jpg)
and [wall](https://commons.wikimedia.org/wiki/File:Geiranger_fjord,_vertical_cliffs.jpg)
also show how small many isolated crowns are on rock. Season, terrain,
exposure, viewing distance and optics differ. No photo enters the renderer.

The table gives mean absolute horizontal divided by vertical differences in
display luma, then the standard deviation of luma divided by its local
mean. The latter uses a 3 px Gaussian and a pedestal of one 8-bit code.
Strong upright bands raise the first ratio. The Hoven shade and sun crops
measured 1.08 / .230 and 1.17 / .183 respectively. These give context for
the texture of a stand, with no universal target for a different scene.

| Native game crop (x, y, width, height) | 56196c0 | 118a3ce | Revised |
|---|---:|---:|---:|
| Snow gully (5, 229, 125, 280) | 1.39 / .152 | 1.39 / .152 | 1.23 / .207 |
| Quarry (568, 220, 360, 320) | 1.27 / .138 | 1.27 / .136 | 1.14 / .171 |

These are single-frame `look` captures using the camera and exposure in
[approach.cpp](approach.cpp). Additional 1920 × 1080 flight checks used
route 1 in the cockpit at 4 s without glasses and route 2 in chase at 5 s.
The floor between trees remains visible on sparse slopes. The rendering
changes keep surveyed positions, heights, crown radii and visibility limits.

## Representation

* [Crown envelope measurements](https://www.silvafennica.fi/article/261)
  motivated distinct growth profiles and asymmetric crowns. The three
  species still use four templates each. Leaders bend sideways, branch
  extension depends on the bend and birch shoots grow in groups about
  the actual forks. The template coefficients are modelling choices.
  The same positions feed all three mesh levels, shoots, atlas and shadows.
* [Bruneton and Neyret](https://onlinelibrary.wiley.com/doi/10.1111/j.1467-8659.2012.03016.x)
  and [Epic's baker](https://dev.epicgames.com/documentation/en-us/unreal-engine/impostor-baker-plugin-in-unreal-engine)
  describe directional images and parallax. [Reshadable Impostors with
  Level-of-Detail](https://onlinelibrary.wiley.com/doi/10.1111/cgf.70183)
  addresses filtering geometry and material across scales.
  [Nanite foliage](https://dev.epicgames.com/documentation/unreal-engine/nanite-foliage?lang=en-US)
  makes aggregate silhouettes explicit in its voxel representation.
  Here the existing 8 × 8 octahedral views fit the runtime budget. Each
  has 64 × 80 texels, with separate half-resolution depth and material.
* In normalized crown space a metre across a tall spruce occupies about
  2.8 times as many texels as a metre along its stem. Isotropic mip choice
  obscured lateral boughs. Scale horizontal derivatives by .64 down to
  .40 as the depth correction resolves. The smaller single-view path
  retains its original footprint. Square and renormalize angular weights
  to reduce overlap of unrelated shoots. The measured loss of area from
  blending masks motivates the cutoff correction `.12 * (1 - w_max)`.
  The same correction applies to both early rejections and the final cut.
  A fixed .40 filter gave more detail and more temporal noise on the gully.
  Taller 48 × 104 and 40 × 104 tiles gave softer flanks.
* For stems the horizontal normal controls intercepted light. Its loaded
  length includes the mix of facets in a pixel. The axial light-access
  coefficient controls visibility. Previously a lit-facing normal also
  increased access, making pale trunks shine below the crown.
* In the Norwegian atlas pass, sample the same 10 m survey as the land.
  Cover and the stem's height relative to the upper layer approximate
  the optical path to the sky. The beam estimate includes reduced shadow
  visibility near backscatter. Where the existing directional map covers
  the point, compare four depths beyond the estimated exit from this tree's
  nominal cylinder, then blend to the analytical estimate at its borders.
  This still approximates interpenetrating crowns, outer boughs and steep
  slopes. There are two extra sampled bindings, ten total, with no extra
  image, draw, instance word or varying.
* The measured stand reflectance scale in [the optical checks](../../botanics/README.md)
  anchors a limited luminance adjustment from the survey. A stable shoot
  mixture varies conifers using [Hovi et al.](https://www.silvafennica.fi/article/10683),
  supplement Table S1.6. Spruce reflectance at 665, 560 and 490 nm gives
  normalized current-year versus older shoot contrasts of .036, .100
  and .050. I use 80% of these as approximate RGB bounds for mixed crowns,
  including pine by analogy. The mixture is synthetic and fixed per tree.

## Checks

`boughcheck stats` compares a 16 m tree at 3 px/m to the visible L0 mesh.
Each row covers four variants, eight elevations and three azimuth sweeps.
Edge counts horizontal and vertical crossings including internal holes.
Y is mean linear luminance over occupied pixels. These columns isolate
the atlas against its own source mesh, before neighbouring trees and fog.
The baseline here already includes the close conifer and branch shadow work.

| Species | Area ratio | Edge ratio | Intersection over union | Y ratio |
|---|---:|---:|---:|---:|
| Spruce | .945 → .968 | .427 → .576 | .708 → .737 | .990 → .996 |
| Pine | .948 → .978 | .448 → .654 | .626 → .663 | 1.007 → 1.015 |
| Birch | .962 → .983 | .438 → .656 | .671 → .690 | .923 → .931 |

Mesh checks found zero degenerate triangles, maximum radius 1.401 and
maximum height 1.029 in normalized units. All 3,672 rolling page checks
passed. The two cached branch shadow walks changed zero occupied samples
after wrapping. Independent partition comparisons differed at 6 and 3
samples respectively, within the existing tolerance.

The camera travelled at 36 m/s forward and 10 m/s sideways for 48 frames
at 24 Hz, after six warm-up frames with temporal reconstruction enabled.
For each successive pair, warp the preceding grayscale image onto the
current one with backward Farnebäck flow and cubic sampling. Divide RMS
residual by the standard deviation of the current image minus a 1.25 px
Gaussian. The clips used H.264 CRF 12. This measures a mixture of shimmer,
compression, genuine occlusion changes and flow error.

| Motion crop (x, y, width, height) | 56196c0 | 118a3ce | Revised |
|---|---:|---:|---:|
| Bank (660, 150, 370, 330) | .429 | .429 | .365 |
| Gully (7, 200, 123, 290) | .273 | .274 | .302 |
| Quarry (560, 220, 310, 302) | .276 | .278 | .258 |

The narrow gully retained more fine detail with a higher residual. A
separate fixed-eye 6× zoom over 72 frames had a largest mean luma step
of .75 codes in the centre after compensating the change of focal length.
At high zoom, explicit mesh tiers still expose individual flat sprays.

RADV 780M median GPU milliseconds for the atlas pass alone, using the
last `forest` timestamp. Ranges give two 48-frame runs where available.
The host was shared. The 1080p bank was close to baseline. The narrower
telephoto view costs more because a larger fraction of the submitted
canopy uses fine texture levels. These timings do not predict RTX frame time.

| View | Before this atlas work | Revised |
|---|---:|---:|
| 1920 × 1080 bank | 4.16–4.25 | 3.92–4.09 |
| 1120 × 700 bank | 2.57–2.73 | 2.90–2.94 |
| 940 × 553 quarry | 1.95 | 2.44–2.88 |
| 345 × 564 gully | .64 | .75 |

## Reproduce

The time rows report frame index, canopy, all forest marks and total GPU
milliseconds. Use `/dev/null` as the output for timing alone. Replace
`bank` with `dense`, `quarry` or `gully` to match the table.

```sh
make -s -j2 -f Makefile -f research/branches/atlas/lab.mk \
    build/look build/boughcheck build/crown-flight
tools/validate build/boughcheck stats
tools/validate build/crown-flight /tmp/bank.rgba bank
tools/validate build/crown-flight /tmp/zoom.rgba zoom 72
ffmpeg -f rawvideo -video_size 1120x700 -pixel_format rgba -framerate 24 \
    -i /tmp/bank.rgba -c:v libx264 -preset fast -crf 12 -pix_fmt yuv420p /tmp/bank.mp4
tools/validate build/look /tmp/gully.png 4956.3 3521.44 645.495 -10.3936 \
    -5.19889 3.7876 193.1 51.4 13.5547 345 168 12 564 assets/olden.efh
tools/validate build/look /tmp/quarry.png 6834.83131 5677.19712 642.43768 \
    -9.84566 -15.65442 -2.56694 193.1 51.4 5.74508 940 168 8.6 553 assets/olden.efh
```

For odd dimensions pad just the last row or column when encoding. Use
OpenCV's `calcOpticalFlowFarneback(current, previous, None, .5, 3, 21, 4,
5, 1.1, 0)` on each listed crop. Exclude a 10 px border from the residual,
then average the 47 ratios.
