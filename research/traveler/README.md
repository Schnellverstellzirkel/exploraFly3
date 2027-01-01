# Kerrville · glasses landing

The target is the continuous final approach in
[Kick Ass Adventure's Grumman Traveler flight](https://youtu.be/SvJ_o_QdmI0?t=118)
into Kerrville Municipal, Texas. Compare the 930 frames in [118, 149)
seconds at 30 Hz. Frame 390 in this interval is 131 s in the video.
The runtime uses measured motion and separately generated geometry.
Keep the source video local. Text overlays and the soundtrack are excluded.

## Camera motion within the cabin

[cabin.py](cabin.py) starts at 131 s and tracks forwards and backwards.
It uses reciprocal pyramidal Lucas–Kanade flow against fixed landmarks,
normalized correlation on two fasteners and point-to-normal constraints
along the curved seal. At each step a robust perspective pose solve
penalizes large translation changes under partial occlusion. Nominal
depths set the scale. This follows the idea of separating background and
moving rigid components in [dynamic structure from motion](https://openaccess.thecvf.com/content/ICCV2025/papers/Chen_Back_on_Track_Bundle_Adjustment_for_Dynamic_Scene_Reconstruction_ICCV_2025_paper.pdf).
Coordinates are right/down/forward. Use the [measured delivered
projection](../video/glasses.md) with a 1,575 px focal length at 1920 × 1080.

The third upper fastener has no target point in the pose solve. In the
separate [720-line track](../rhythm/GLASSES.md) take every 26th sighting
of that fastener to estimate its location relative to the cabin. Project
that point into the remaining 524 views. The 1080-line equivalent error
was 1.41 px median, 2.37 px at p90 and 4.38 px at p99. Both encodes
come from the same flight. This checks the track at that point. The
absolute head translation and the unknown dimensions of the cabin remain
coupled, especially when only the upper frame is visible.

To reproduce, use a local 1920 × 1080, 30 Hz copy, a scratch directory,
FFmpeg, OpenCV, Python, NumPy and SciPy. The last argument to the script
is optional and runs the independent landmark check.

```sh
mkdir -p .cache/traveler
ffmpeg -v error -ss 118 -i "$SOURCE" -an -frames:v 930 -vf extractplanes=y \
    -pix_fmt gray -f rawvideo .cache/traveler/grumman.luma
python3 research/traveler/cabin.py .cache/traveler .cache/rhythm/meta/track-118.csv
```

Follow [the joint profile fit](rig.md) for the refined poses and shared
3D model used by the game. The held-out fastener reprojection error has a median of 0.52 px.
The same notes cover the fitted header. After installing its two staged
outputs, check all 223 joining edges in the game mesh with

```sh
make -f Makefile -f research/traveler/lab.mk build/survey-header
build/survey-header
```

## Runway 12

The north-west end of the asphalt is (0, 0, 0). X runs to the right,
Y down the runway and Z up, all in metres. The [surveyed endpoints,
width and displaced threshold](https://www.airnav.com/airport/KERV) set
the metric scale. Cross-check the [airport plan, page 7](https://www.dot.state.tx.us/avn/avninfo/notice/consult/rfq24mpkerrv00024.pdf#page=7)
and [FAA marking dimensions](https://www.faa.gov/documentLibrary/media/Advisory_Circular/150-5340-1M-Chg-1-Airport-Markings.pdf).
The initial layout followed measurements on [USDA NAIP, via USGS](https://imagery.nationalmap.gov/arcgis/rest/services/USGSNAIPImagery/ImageServer).
The nominal displacement is 209.55 m. The [vector layout](markings.md)
uses laser intensities to refine those positions. Transverse arrows on a
7.62 m pitch, the bar and eight long stripes give independent baselines.
The [pavement fit](grade.md) recovers both longitudinal grade and crossfall
from USGS ground returns. The original seed in `runway.py` used the coarser
[USGS 3DEP](https://elevation.nationalmap.gov/arcgis/rest/services/3DEPElevation/ImageServer)
centreline profile.

Run `python3 research/traveler/runway.py` for the six-parameter initial
estimate at 131 s. It minimizes a robust error in image coordinates
using 18 approximate paint landmarks. The results are in-sample.

To render this pose at native resolution, use the same GPU setup as the
game and run the following from the project root.

```sh
make -f Makefile -f research/traveler/lab.mk build/traveler-probe
build/traveler-probe /tmp/runway.png 13 12 1920 1
```

The last argument selects the glasses pipeline. Use 0 for the resolved
clean view. Paint coverage uses the projected footprint of a pixel along
each marking, including the perspective shear at a grazing angle.

## Motion track

The [exterior trajectory fit](trajectory.md) couples the surveyed paint
and skyline observations with the independently tracked cabin.

`assets/kerrville.track` stores 930 frames at 30 Hz covering `[118, 149)` s
as 16 little-endian `float32` channels per frame (59,520 bytes total):

- `0..2`: camera eye `(x, y, z)` in metres in the runway 12 frame
- `3..5`: world orientation `(yaw, pitch, roll)` in radians
- `6..8`: cabin-relative rotation vector in right/down/forward coordinates
- `9..11`: cabin-relative translation offset in metres (right/down/forward)
- `12` gives the unwrapped centre angle after removal of one turn per sample.
- `13..14` give scan gradients over the **physical** sensor, normalized by
  the reference frame size. See [the readout fit](rotor.md).
- `15` gives angular speed in radians per second.

`Approach::sample` interpolates the 30 Hz stations with cubic Hermite
segments. It restores the whole turn in both viewing modes for continuous
motion on high refresh displays. Only the recording uses a scanning sensor.

## Terrain and airfield atlas

`assets/kerrville.ground.zst` packs three runway-aligned layers in
`EFKERR02`. The two unsigned 16-bit elevation fields have a common origin
and relative vertical datum at 479.525 m. The data start at cell centres.

- The 1856 × 1856 local surface spans x = −2321.25…2318.75 m,
  y = −1296.25…3343.75 m and z = −64…192 m. Its 2.5 m samples
  combine lidar, elevation grids, runway profile and road grades.
- The original 1024 × 1024 regional layer spans x = −20480…20480 m,
  y = −6000…34960 m and z = −192…320 m. About 16.7% used extrapolated
  heights. At load time [the valley survey](skyline.md) replaces these
  corners and extends the mesh to a 61.44 km square. The same study
  covers the outer canopy, finite air paths and sky lighting.
- The 2048 × 2048 material field spans x = −2048…2048 m and
  y = −1024…3072 m. The four channels describe reflectance,
  vegetation or water, compacted ground boundaries and sky visibility.
  See [surface processing](roads.md) for units and limitations.

Follow the [woodland and structures instructions](canopy.md) first.
Use the cached elevation GeoTIFFs `kerz`, `kervalley` and `kerfar`
in `$match`. The commands below write into a staging directory.

```sh
mkdir -p "$output"
python3 research/traveler/ground_cover.py "$scratch/all"
python3 research/traveler/grade.py "$scratch/all" --layout shaders/airfield_layout.inc
python3 research/traveler/pack_ground.py "$match" "$scratch/all" "$output"
python3 research/traveler/markings.py "$output/kerrville.paint.zst"
cp "$scratch/site.zst" "$output/kerrville.props.zst"
cp "$scratch/stand.zst" "$output/kerrville.stand.zst"
```

## Capture from the game

```sh
make -f Makefile -f research/traveler/lab.mk build/fly build/traveler-probe
build/fly --airfield --start 13 --capture runway.png --size 1920x1080
build/fly --airfield --film approach.mp4 --fps 30 --seconds 31 --size 1920x1080
research/traveler/check-capture
```

In the interactive build **T** switches control to the pilot at the displayed
instant. The [airframe](airframe.md), [tyres](gear.md) and [seat](seat.md)
inherit the earlier pose and velocities. The first draw holds the transfer
pose. Subsequent frames use the common 240 Hz clock and the signed duty of
each control inside each tick. A fractional final step on a copy carries
the current command to the presentation instant without feeding any
predicted gear impacts or head motion back to the next tick. Clock speed
and free look survive the handoff. **P** pauses, **R** replays, **1–5** seek
the approach. **Space** closes the throttle and applies the brakes after
takeover. Moving only the throttle uses **Shift** and **Ctrl**. A throttle
release holds the current lever, even during a pad-to-keyboard transfer.

After an impact, restart 210 m above the highest sampled point on the next
720 m of the intended course, sampled every 20 m. A 256 m inset from the
survey boundary returns the plane toward its earlier starting point. The
exercise covers terrain and the road decks. Obstacles have no contacts.
`build/traveler-run-test` tests matching views and engine loads on handoff,
equal eyes and wheel state at 24 and 511 Hz under different clock speeds,
and impact and boundary recovery. The optional labs in `flight.mk` and
`seat.mk` test the detailed mechanics.

The start time is relative to the beginning of the take and wraps every
31 seconds. The CLI keeps the tracked optics by default. Use `--no-glasses`
for the clean view. `--record` and `--replay` handle Wyvern inputs only.
The track carries no recorded sound. Live playback and exports use the
same [piston and tyre synthesizer](../sound/piston.md). Engine speed and
forward velocity follow the aircraft, even when looking around. Slowing
the track advances its controls more slowly while the engine keeps its
physical pitch. Pause and focus loss fade to silence. Use `--mute` to
skip the audio device or write silent stereo PCM.

For a packaged build, pass the extracted `fly` launcher as the argument to
`check-capture`. It compares both CLI views to the probe on the same GPU
after twelve warm-up frames. It verifies a lossless film, identical stereo
PCM through wheel spin-up at 1, 24, 60 and 120 fps, exact mute, and an MP4
that crosses the loop boundary. The checks require FFmpeg and ffprobe.

## Native video comparison

See [error by surface, spatial scale and motion](gaps.md) for a breakdown
of the full clip and repeatable checks on capture and rendering.

Use `compare.py` with NumPy, OpenCV, Python 3.10+ and FFmpeg.
Keep the reference on the local machine. Use 30 Hz, 1920 × 1080 and no HUD.

```sh
python3 research/traveler/compare.py "$SOURCE" approach.mp4
python3 research/traveler/compare.py "$REFERENCE_STILLS" "$GAME_STILLS"
```

The movie test compares the 930 decoded game frames, starting at frame 0,
to the 930 source frames starting at 118 s. Only rectangles around the
three publisher graphics are removed. Neither picture is scaled, aligned
or colour matched. Exact means every 8-bit RGB channel matches at the
same pixel. The two tolerance columns require **all** channels to be
within 8 or 16 levels. MAE averages absolute per-channel error. The
temporal error compares changes in 709 luma over consecutive frames on
their common visible area. Encoder differences and noise count.

The quick test reads PNGs called `f118.png` and so on. Capture these with
`--start` set to the video second minus 118. Six frames at 118, 124, 131,
134, 137 and 142 s are available to fit the lighting. The eight checks at
126, 127, 129, 133, 135, 136, 138 and 148 s sample other instants from
the same landing. This tests interpolation on one shot. Camera tracking
already used the whole sequence.

## Occlusion and timing

Draw opaque cabin, scenery and vegetation into the same depth attachment.
Use the sign of the spare HDR component to distinguish cabin, exterior and
open rays. Compare exterior distance in D32 precision against the terrain
interval, including the point at the far end. Apply aerial attenuation,
the rotor and the curved screen once to the winning radiance. Skip
already shaded cabin interiors. No second colour allocation is needed.
This retains the limitations of the height solver itself at long range.

Run `make -f Makefile -f research/traveler/lab.mk build/traveler-timing`
and `build/traveler-timing 1920 0 930 1`. The arguments are width, first
frame, frame count and whether to use the glasses. There are 96 warmup
frames, no capture or presentation, and one 30 Hz pose step per timed
frame. Queue measurements are retired in order with the same harness as
the Wyvern. Timestamp boundaries inside a draw can be pipelined. Prefer
total frame times to inferring the time of a short draw in isolation.

Two interleaved pairs on an RTX 4060 Laptop at 1080p measured median
GPU times of 1.756 and 1.744 ms at e5b500a and 1.450 and 1.456 ms
with shared visibility. The 99th percentiles fell from 1.932 and 1.984
to 1.590 and 1.597 ms. These timings predate the dense lidar forest.

## One surface for sight and contact

A per-pixel march with a fixed iteration limit is particularly expensive near
the horizon. A shortcut based on the recorded descent also fails for a pilot
below the ridgeline. We considered [cone stepping](https://diglib.eg.org/server/api/core/bitstreams/c6853f7d-4962-412f-927e-462fe29031d1/content)
and the [RTIN hierarchy](https://github.com/mapbox/martini). The latter lets
the camera, cockpit, props and ground share hardware visibility, gives contact
queries the exact same triangles, and allows one offline-quality solve at load.

We use a single integer lattice for two nested grids. On this site its step is
2.5 m, aligned with the local elevation samples in the current pack.
Each coarse cell spans 16 steps. Refinement uses the vertical midpoint residual
plus the larger accumulated child bound, normalized to the local budget. Both
sides of each edge agree before the parent level runs. The outer mesh leaves a
hole and reuses the actual indices around the fine perimeter, splitting the
incident coarse edges into fans. There is no overlap or extra wall to hit in a
dive. Each page keeps its real min and max elevation. Adjacent visible index
ranges share a draw. Visibility needs only a depth write per covered sample.
The material pass still uses filtered DEM gradients at its own pixel footprint.

```sh
make -f Makefile -f research/traveler/lab.mk build/survey-surface build/traveler-timing
build/survey-surface
build/traveler-timing 1920 0 930 1
```

The 1856² local survey now uses [contact constraints](roads.md#physical-contacts).
The following performance figures refer to the original 1024² local survey.

With a 7.5 cm budget, all 1,563,391 interior edges appeared in opposite pairs,
the signed area matched the footprint exactly, and the maximum sampled inner
residual was 7.49 cm. The largest two-sided probe displacement from the seam
was 2.54 µm or less for 10 µm offsets. These errors are relative to the
blended source grids, independent of the survey's absolute accuracy.

An alternating before/after/after/before run on an RTX 4060 Laptop at
1920×1080 with glasses across 930 consecutive frames gave 1.438, 1.068, 1.069
and 1.456 ms median GPU time. P99 was 1.745, 1.148, 1.148 and 1.589 ms.
The comparison starts at 2cb60cf and excludes display, readback and encoding.
On eight held-out reference stills, RGB MAE moved from 12.548 to 12.482
levels per channel. This is a visibility and consistency change with little
effect on matching the filmed scene.

For repeated root placement, group 16 consecutive faces from the binary
triangle traversal under one integer XY bound. A group may straddle a page,
so exact tests use only the overlapping subrange. The index adds 521,264
bytes for this mesh. In a sweep of 4, 8, 16 and 32 triangles per group,
the 100,000 trajectory queries in `survey-surface` took 0.44, 0.32, 0.28
and 0.33 µs per query. The original scan took 1.82 µs. On one Ryzen 7
7840HS logical CPU the 128,866 real root queries took 246.8 and 248.9 ms
before grouping and 35.5 and 35.3 ms afterwards. The two arrays of float
heights compared byte for byte. Index construction added about 3 ms.

For zoom-dependent terrain submission and edge constraints on the wider
survey see [adaptive views](views.md).
