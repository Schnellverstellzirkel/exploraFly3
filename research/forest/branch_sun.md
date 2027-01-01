# Sun between neighbouring trees

In the [Chlorophyll ascent at 163 s](https://youtu.be/VC_NUxbeA0E?t=163)
the 800 × 720 lower-right crop at (1120, 360) shows bright groups of
leaves in front of very dark openings. During the ascent the groups
stay attached to the branches. This is a visual target. There is no
timing or implementation inference from that video.

## Observations

Native crops are 580 × 332 pixels, origins measured from the top left.

* [Scots pine at Os](https://commons.wikimedia.org/wiki/File:NorwegianScotsPineForest_Os_Hordaland.jpg),
  (485, 199). Short orange sun patches cross a bole. Neighbouring trunks
  of similar diameter at the same height remain in shade.
* [Mountain birch, Trollheimen](https://commons.wikimedia.org/wiki/File:Mountain-birch-Trollheimen.jpg),
  (1050, 965). Exposed bark and grass contrast strongly with shaded
  surfaces directly behind them. In
  [Hodnett's Oslo downy birch](https://commons.wikimedia.org/wiki/File:Downy_Birch_(Betula_pubescens)_-_Oslo,_Norway_2020-09-02_(05).jpg)
  at (255, 1780), a few bright blades break up the dark interior.
* Moving camera, (120, 450) at 1.0 and 1.36 s in two 1080p 25 Hz
  clips by NaIzletuSi. In [direct light](https://commons.wikimedia.org/wiki/File:2022-10-12_V_GOZDU.webm)
  the dark cavity between sprays moves with the brighter tips. On the
  [shaded path](https://commons.wikimedia.org/wiki/File:2022-09-30_V_GOZDU.webm)
  layers of trunks cross with little local warmth. These are comparison
  scenes from another country, with different lighting and exposure.
  No image or video supplied game textures.

## Choice and limits

[Geist and Steele](https://people.computing.clemson.edu/~geist/recent_papers/trees.pdf)
treat scattered light through a forest volume. [Leblanc and Conte](https://advances.realtimerendering.com/s2025/)
discuss ray traced indirect light for the dynamic world of Assassin's
Creed Shadows. Here the missing interaction is primarily **direct** light
blocked by the next tree. The sky response already integrates a hemisphere
over each branch template. [Brito et al., HPG 2023](https://cjsb.github.io/hpg2023/voxel-filtered-appearance.pdf)
provide a useful precedent for separating the appearance and visibility
representations. Keep the existing response, use a stable mesh for the
light projection, and let the eye resolve finer shoots independently.

[Moment shadow maps](https://www.momentsingraphics.de/JCGT2017.html),
[log transmittance moments](https://www.momentsingraphics.de/I3D2018.html)
and [importance deep shadow maps](https://onlinelibrary.wiley.com/doi/10.1111/cgf.70178)
can account for multiple partial occluders. Here most of the openings
are already present in the projected leaf masks. A single D16 depth
attachment costs 2 MiB and retains hardware depth rejection. This choice
loses the number and materials of overlapping hits. The residual 5.5%
beam is a canopy approximation, including on bark. The method does not
simulate multiple scattering, indirect light between trees, wind-driven
changes to the mask, or exact shadows of individual terminal needles.

1. Choose **all** stems intersecting a 32 m square extruded in sunlight,
   up to 1,024. Include trees behind the camera. Use the actual root
   height correction, species, variant, instance rotation and dimensions.
   On overflow, keep the existing analytical and grove shadows. The fixed
   middle branch level projects woody triangles and alpha-tested sprays.
   Switching view detail, turning or zooming never changes those donors.
2. Snap to 4 m steps on both light axes and 16 m in depth. The depth
   interval runs from 32 m behind the origin to 64 m toward the sun.
   The 1,024² map's 31.25 mm pitch and world phase stay fixed. Move one
   step by clearing and rasterizing just the incoming band, splitting at
   the wrap with disjoint scissors. Change the sun, move in depth or
   jump further and redraw the whole map. The receiver uses a repeated
   sampler to preserve bilinear comparison footprints across seams.
3. Reconstruct the receiver from eye depth once it wins visibility. Use
   the distance to the blocker to set the filter radius, following the
   principle of [percentage-closer soft shadows](https://developer.download.nvidia.com/shaderlibrary/docs/shadow_PCSS.pdf).
   Interpolate four central radii, capped to 12–52 mm for four rotated
   bilinear comparison taps. The short depth bias ramps from 20–55 mm.
   Replace the internal direct visibility at 8 m and closer. Return to
   the existing model over 8–13.75 m. During handoff, the packed foliage
   buffer lacks a spare visibility channel, so estimate the old visibility
   at 0.44 for normalization. Ground, tufts and understorey receive the
   corresponding exposure. Plant contact, cloud and terrain tests remain.

## Checks on Radeon 780M

[Inspection](inspection.cpp), four measured frames, automatic metering,
1920 × 1179. Mean display luma, 490 × 244 native crops. Integration also
changed the camera, shoot geometry and ground.

| View and origin | 56196c0 | 118a3ce | With branch projection |
| --- | ---: | ---: | ---: |
| spruce (763, 277) | 58.3 | 58.3 | 53.2 |
| roots (734, 440) | 69.4 | 69.5 | 49.2 |
| birch (800, 480) | 52.8 | 52.7 | 46.9 |
| pine (899, 445) | 97.4 | 97.3 | 52.7 |

For isolation, compare the same integrated renderer with the projection
absent and present. In the 1920 × 1080 [crossing](crossing.md) at 12 Hz,
the crop (650, 515), 450 × 385, changed from mean 60.0, SD 9.3 to mean
51.3, SD 12.1 at departure. A bright strip crossed a branch, leaving
spray interiors in shade. At frame 5 the mean fell from 76.5 to 62.8.
Over the final two seconds the crop means differed by at most 0.001.
At fixed views, more light reaches exposed parts of the spruce trunk
and less reaches the lower pine. The latter is now very dark with little
tonal separation. The forest floor has fewer, smaller flecks. These are
qualitative comparisons and the reference photographs are more textured.

* Over 84 crossing frames the maximum difference in crop mean between
  full redraw at each grid step and rolling updates was 0.00023 codes.
  For the 960 × 540, 32 Hz sixfold zoom, p99 local change across 144
  fixed angular patches was 0.715 codes without the projection and
  0.434 with it. Darker scenes also lower this metric.
* The [independent light-space probe](branch_sun.cpp) moves in the
  light plane while changing yaw and zoom over 32 frames. Zero of
  2,049,888 occupied central samples at the crossing and 1,959,904
  roadside changed by more than two depth units after alignment.
  Separating donors into disjoint variant sets yielded 571,955 and
  247,633 samples covered by different trees at least 29 cm apart.
  A fresh maximum of both depth maps differed by over two units at 5
  and 2 out of 1,048,576 texels respectively. Raster rounding and
  clipping differ along the edges of a shifted projection.
* The original 40 m, 1,536² trial with full-detail casters reached
  2.72 M triangles and averaged 4.46 ms per update at the crossing.
  The final pass drew at most 222,456 triangles there. Full initialization
  cost 1.35 ms. Six moving updates averaged 0.178 ms each. Roadside,
  initialization cost 0.86 ms and seven updates averaged 0.090 ms. The
  remaining frames reused the map. Times include validation overhead.
* At the static crossing start in 1080p, two 56-frame median times
  for classification plus foliage lighting were 0.911 and 0.938 ms
  with the receiver lookup removed, 1.003 and 0.993 with integer wrapping
  and 0.972 and 0.981 with repeated gathers. These small differences
  depend on load. The captures use the same hardware and no validation.
  Route 7 chase at 2 s changed by one code in 20 of 2,073,600 pixels.

The optional `discipline-scene` byte comparison found 40 differing bytes
of 5,577,696 in the integrated control and 17 with this patch. A second
instrumented run found 14 and no frame activated the close shadow grid.
Vulkan synchronization validation reported no errors. The pre-existing
byte mismatch remains unresolved.

## Reproduction

Run in the project root. Remove each raw file before recording the next.

```sh
make -s -j2 -f Makefile -f research/forest/lab.mk build/forest-branch-sun build/forest-orbit build/inspection
tools/validate build/forest-branch-sun
build/inspection .cache/close 4 1920 shoots
build/forest-orbit .cache/cross.rgba 1920 12 crossing
build/forest-orbit .cache/zoom.rgba 960 32 zoom
python3 research/forest/zoom.py 960 .cache/zoom.rgba
```
