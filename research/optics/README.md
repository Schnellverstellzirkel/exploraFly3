# Image formation in flight

All landscape views use the game's live renderer and terrain derived from
© Kartverket under CC BY 4.0. See [terrain sources](../../assets/SOURCES.md).
User photographs stay local. The calibrated poses and pixel rectangles live
in [matching](../matching/README.md).

## 1. Which subpixel points fit a short history?

The [NVIDIA research survey](https://research.nvidia.com/labs/rtr/publication/yang2020survey/)
separates sample placement from history validation. Microsoft's
[Temporal AntiAliasing sample](https://learn.microsoft.com/en-us/samples/microsoft/xbox-gdk-samples/temporalantialiasing/)
compares three point sequences. AMD's
[FSR 3.1 integration](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/super-resolution-upscaler/)
uses Halton bases two and three. We can specialize for a fixed native
resolution, one actual scene sample per refresh and eight phases. This leaves
all terrain and material detail available at display resolution.

We measure a binary edge crossing a square pixel. Vary its angle uniformly,
integrate squared coverage error over perpendicular offset in pixels and
average over all eight phases. For an edge with normal `n`, the interval
between two projected positions has length `abs(dot(n, a-b))`. The average
over all angles is `2/pi` times the distance. Expanding the squared error
therefore gives an exact, small pairwise sum. With independent samples
`P, Q` drawn from the weighted pattern and independent uniform pixel samples
`U, V`, integrated error is

```text
2/π × (E |P−U| − ½ E |P−Q| − ½ E |U−V|)
```

[The search](samples.cpp) evaluates all 40,320 placements with one sample per
row and column of an 8 × 8 grid. For the best 128 configurations at equal
weight, it scores all 5,040 distinct cyclic orders with current weight 0.25
in a steady exponential history. The samples have a zero centroid, exact
binary offsets and no repeated X or Y coordinate.

```sh
c++ -O3 -std=c++20 research/optics/samples.cpp -o build/samples
build/samples
```

| Root integrated error | Equal weights | Current 1/8 | Current 1/4 |
|---|---:|---:|---:|
| Halton(2,3) samples 1…8 | .080962 | .089311 | .113111 |
| Halton translated to zero centroid | .071161 | .080533 | .106317 |
| Ordered eight rooks | .063336 | .074036 | .102406 |

This measures edge integration in isolation. It says little about motion,
rainbow patterns, shading flicker or history rejection. Those require
separate experiments below. Offsets enter both the inverse ray transform
and the raster projection in normalized device coordinates. Positive Y
travels down. Frustum selection covers the jittered edges. The overscanned
reflection camera stays centred. At zero offset, the Oldevatnet photograph
pose, its categorical mask and the low-level aircraft view remained
byte-identical to their pre-change PNGs under Vulkan synchronization
validation on the RTX 4060 Laptop GPU.

## 2. Can we avoid a full motion-vector buffer?

[Microsoft's implementation](https://learn.microsoft.com/en-us/samples/microsoft/xbox-gdk-samples/temporalantialiasing/)
combines background and object velocities. The
[XeSS integration notes](https://www.intel.com/content/www/us/en/developer/articles/technical/xess-sr-developer-guide.html)
describe jittered samples and dilated motion. [Epic's temporal reconstruction guide](https://dev.epicgames.com/documentation/unreal-engine/temporal-super-resolution-in-unreal-engine)
discusses incorrect velocities from moving objects and translucent materials.

This renderer has one moving rigid body. Compute current-to-previous pixel
transforms twice per frame, once for the world and once in aircraft
coordinates. Compose these in double precision before narrowing 24 numbers
to float. For axial depth d, a three-row matrix applied to `(px,py,1,1/d)`
produces the previous homogeneous pixel position. Its third component times
d also predicts previous axial depth. Distant sky uses zero inverse depth.
No jitter belongs in either centred camera. Colocated chase or cockpit eyes
can move hundreds of metres per second without dragging the aircraft across
the history.

Use spare HDR16 alpha for axial metres. Positive denotes static surfaces,
negative denotes the airframe. The last negative code, −65504, rejects
spinning-blade history. The value 65000 marks distant sky. Translucent
canopies and rotor discs retain the opaque layer's depth. This avoids
writing, synchronizing and reading a two-channel velocity image. The
approximation does not follow waves, transparent glints, flexible vegetation
or animated controls independently.

[The CPU test](../../tests/optics.cpp) crosses poles and ±6,370 km origins
at 718 × 1280, 1920 × 1080 and 3840 × 2160. Among 15,433 in-frame comparisons
against an independent double projection the largest position error was
0.000893 px, with 2.02e−7 relative axial error. After separate binary16
depth rounding, maximum position error rose to 0.007812 px beyond ten metres
and 1.342189 px in the most extreme sub-ten-metre cases. Restricting motion
to 96 pixels per frame lowered the overall maximum to 0.034313 px.
The renderer drops history for very fast motion, camera cuts, clock jumps
and view switches. This is a transform test, excluding errors caused by
sampling different surfaces.

## 3. What keeps a moving ridge sharp?

[The TAA survey, sections 4–6](https://www.leiy.cc/publications/TAA/TemporalAA.pdf)
describes neighbourhood tests and blurring from reused bilinear samples.
[Intel's implementation](https://github.com/GameTechDev/TAA/blob/main/MiniEngine/Core/Shaders/TAAResolve.hlsl)
and [TU Wien's Vulkan comparison](https://www.cg.tuwien.ac.at/research/publications/2023/cech-2023-taa/cech-2023-taa-Report.pdf)
motivated testing a five-point cross, depth rejection and cubic filtering.
[The FSR 3.1 integration guide](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/super-resolution-upscaler/)
motivated flagging moving propeller blades separately.

The implementation uses a cross of scene-linear samples, compressed into
luminance and signed opponent colours. A quadratic through each of its
two rows estimates the centred value. Summing those two one-dimensional
corrections avoids a 3 × 3 kernel. Monotone bounds contain the resulting
colour. Pick the closest surface for motion and compare its expected axial
depth against the preceding surface. Compare against neighbourhood bounds
again after five bilinear reads approximating cubic convolution of history
with coefficient −0.75. This discards the product of the distant X and Y
corrections. The temporal blend uses the larger of the two one-dimensional
interpolation variances `f(1-f)`, where `f` is fractional texel phase.
Use more of the fresh sample at half-texel displacement where interpolation
attenuates the most detail. With the new sample weight increasing from 1/8
to 1/3, the infinite exponential sum's effective sample count drops from 15
to 5. Fast motion additionally reduces reliance on history.

### Controlled experiment

Keep the native pixel footprint, mesh density and material shading the same.
For every tested frame evaluate a separate 4 × 4 grid of camera offsets,
reconstruct display-linear components from sRGB bytes, average and encode.
Report display luma RMSE in byte values. This reference includes final
quantization and dither. It measures coverage and temporal reconstruction
against a display-referred spatial average. It does not measure physical
radiance error or perceptual quality in isolation.

```sh
make -f Makefile -f research/optics/quality.mk build/optics-quality
build/optics-quality -1 4 640
tools/validate build/optics_gpu
build/optics
```

[Six scripted paths](quality.cpp) use 16 warmup frames and eight measured
frames at 640 × 360. Delta is RMS change in the error relative to each
frame's oracle. Edge pixels have reference luma gradient above 12 using
backward differences. All values below use the early renderer snapshot
before the new camera response, landscape and aircraft revisions.

| Motion | Centred | Temporal | Edge centred | Edge temporal | Delta centred | Delta temporal |
|---|---:|---:|---:|---:|---:|---:|
| Static | 2.973 | 0.981 | 7.852 | 2.417 | 0 | 0.505 |
| Ridge roll | 2.916 | 1.963 | 7.717 | 4.856 | 4.118 | 2.495 |
| Flypast | 3.217 | 1.939 | 7.532 | 4.405 | 3.056 | 2.094 |
| Cockpit | 2.713 | 1.502 | 9.335 | 4.682 | 2.191 | 1.556 |
| Solar glitter | 2.776 | 2.168 | 7.565 | 6.365 | 3.956 | 2.727 |
| Fast pan | 3.140 | 1.804 | 7.257 | 4.177 | 4.443 | 2.523 |

A first-derivative correction with Catmull–Rom and fixed 1/8 current
weight had 2.925 ridge roll and 3.436 glitter RMSE, both worse than a
single centred sample. Replacing just its cubic filtering with bilinear
worsened them to 3.987 and 3.957. Changing only to a phase-dependent
weight lowered them to 2.085 and 2.276. The final cross quadratic and
cubic coefficient improved these further. Static surfaces still show
sub-byte frame-to-frame variation. Direct reflections remain the hardest
moving test, as a translated water surface is a weak predictor of glitter.

The [Vulkan regression](../../tests/optics_gpu.cpp) runs the live shader
on an odd 143 × 79 target. At 4.25 pixels per frame the largest background
error outside a moving rectangle plus a two-pixel guard was 1/255.
A sloping stationary edge had 792 partially covered pixels across eight
phases. Resetting after motion reproduced the original image exactly.
After 25 temporal frames, both categorical masks remained byte-identical.
The [photo inspector](../../tools/detail) at 3× magnification showed a
smoother ridge at the pyramid summit. One-pixel residual RMS in the
225 × 164 crop dropped from 5.00 to 4.10 in the initial temporal version
while the photograph has 6.00. The missing fine rock and snow structure
needs material and lighting improvements.

### Timing and bandwidth

One 8 × 8 compute pass writes both history and the display image. Two
RGBA16F history images add 16 bytes per pixel, 31.64 MiB total at 1080p.
The ideal unique footprint per frame is 28 bytes per pixel, comprising
eight bytes each for current, previous and new history plus four display
bytes. Spatial reuse and cache residency strongly affect physical traffic.
The shader ordinarily requests five current samples, five bilinear history
samples and one history depth read. It avoids per-frame allocations, extra
CPU waits and a full motion target.

In the private baseline `build/cost 1920 720 180` on the RTX 4060 Laptop,
median GPU time changed from 0.0492 ms for print to 0.2058 ms for the
combined pass. Its mean, p95 and p99 were 0.2356, 0.4342 and 0.9380 ms.
Median CPU recording and submission for the whole renderer was 0.0701 ms,
p95 0.1228 and p99 0.2301. Median GPU total was 0.8570 ms. Timed wall
throughput after warmup was 1007.9 actual offscreen frames per second.
These measurements used one pinned logical CPU and a busy machine.
They exclude the desktop, presentation and changes by other contributors.

Doubling test width to 1280 reduced ridge roll error from 2.717 to
1.806 and glitter error from 3.612 to 2.699. The same GPU regression
under RADV on the Radeon 780M gave 788 partial pixels and a 1/255 trail.
At 1280 × 720, 240 frames after 60 warmup, that integrated GPU's resolve
took 0.4036/0.4397/0.4650 ms at p50/p95/p99, with 596.4 FPS headless.

## 4. How much does an aircraft-mounted action camera bend the horizon?

[GoPro's lens chart](https://community.gopro.com/s/article/HERO10-Black-Digital-Lenses-FOV-Informations?language=en_US)
estimates 92° horizontal and 61° vertical for the 16:9 linear lens with
electronic stabilization disabled, and 87° by 56° with a standard crop.
[The linear projection](https://community.gopro.com/s/article/What-is-Linear-Field-Of-View-FOV?language=en_US)
corrects barrel distortion. We use `actionFov(aspect, horizontal)` to
compute a square-pixel vertical angle, 60.440385° and 56.185937° respectively
at 16:9. The CPU test checks the selected angles at four aspect ratios and
three fields of view. There is no separate warp or permanent horizon lock.

A cross-check uses cockpit GoPro B-roll by Airman 1st Class Anthony
Clingerman, 48th Fighter Wing, via DVIDS, [743229](https://www.dvidshub.net/video/743229/f-15-gopro-b-roll)
and [720624](https://www.dvidshub.net/video/720624/f-15-gopro-b-roll).
The appearance of U.S. Department of Defense visual information does not
imply or constitute DoD endorsement. No video asset is used by the game.

[Plumb-line calibration](https://www.mdpi.com/1424-8220/14/9/17471)
and [BabelCalib](https://openaccess.thecvf.com/content/ICCV2021/papers/Lochman_BabelCalib_A_Universal_Approach_to_Calibrating_Central_Cameras_ICCV_2021_paper.pdf)
require actual geometry constraints. The curved cockpit rim dominating
720624 supplies no straight-line reference. On 743229 we can test the
hypothesis of a strong radial component with the same sign across shots.
[The numerical probe](curvature.py) fits `y = a + b x + c x²` using
horizontal coordinates in half-widths and heights in source pixels.
Changes in `c` with horizon displacement should be consistently negative
for strong barrel distortion. The landing shot at 69–84 s has a median
bow of +10.93 pixels. The haze band in formation at 44–64 s has +5.11.
Curvature slopes from short differences are more informative here than
an absolute bow against a landscape with unknown heights.

| Separation | Landing, 58 frames retained | Formation, 78 frames retained |
|---|---:|---:|
| 0.25 s | −0.043 | +0.011 |
| 0.50 s | −0.063 | +0.009 |
| 1.00 s | −0.068 | +0.009 |

```sh
# Expects the two 1024 × 576 source MP4s in .cache/footage/
python3 research/optics/curvature.py
```

The signs disagree. Earth curvature, terrain, canopy refraction, cropping
and electronic stabilization confound any optical coefficient. We retain
the digitally rectified camera model. Its field of view is a documented
design choice. The exact camera hardware and capture mode are unknown.

## 5. What does a mounted camera let clip?

[This numerical pass](exposure.py) reads the original decoded Y′ planes in
the two DVIDS clips, one frame in every 15. Both streams have 1024 × 576
pixels, 60000/1001 fps, AVC compression, 4:2:0 and unspecified transfer,
range and primaries. Use 16 and 235 as provisional video black and white,
counting inclusive tails. For each frame, measure percentiles across
589,824 pixels without any colour or exposure adjustment. Then average
the measurements over the shot. Ctop is RMS CbCr distance from (128,128)
in blocks whose four luma samples reach within four codes of p99 or
brighter. It distinguishes near-neutral blown highlights from a blue sky
that remains coloured.

```sh
python3 research/optics/exposure.py 743229
python3 research/optics/exposure.py 720624
```

| Clip | Seconds | Frames | p1 | p50 | p95 | p99 | ≤16 % | ≥235 % | Ctop |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 743229 | 5–10 | 20 | 20.10 | 101.55 | 207.35 | 228.25 | .16 | .01 | 1.51 |
| 743229 | 18–23 | 20 | 22.35 | 119.30 | 207.65 | 231.85 | .14 | .06 | 1.62 |
| 743229 | 26–38 | 48 | 22.54 | 93.12 | 225.46 | 233.04 | .12 | .17 | 2.28 |
| 743229 | 45–63 | 72 | 53.82 | 122.71 | 201.57 | 210.35 | .00 | .00 | 8.40 |
| 743229 | 70–83 | 52 | 23.54 | 133.00 | 223.25 | 233.00 | .09 | .11 | 1.52 |
| 720624 | 0–10 | 40 | 20.38 | 96.83 | 212.18 | 227.40 | .16 | .15 | 7.09 |
| 720624 | 30–42 | 48 | 23.08 | 118.98 | 201.98 | 223.65 | .16 | .20 | 6.53 |
| 720624 | 50–60 | 40 | 21.45 | 105.50 | 205.00 | 225.05 | .19 | .18 | 5.82 |
| 720624 | 104–116 | 48 | 22.44 | 108.90 | 207.31 | 232.27 | .18 | .50 | 4.38 |
| 720624 | 141–155 | 56 | 21.05 | 110.11 | 219.66 | 230.11 | .14 | .14 | 7.67 |
| 720624 | 169–176 | 28 | 21.04 | 111.96 | 218.86 | 228.75 | .14 | .11 | 8.29 |

For 720624 at 50–60 s the 95th percentile of absolute changes in p50
between consecutive quarter-second samples reaches 15.1 codes. At
169–176 s it is 2.7. In those two segments p99 changes by at most 6.1
and 1.0 respectively at the same percentile. The video shows sun moving
between sky, wing and pilot, with digital reframing and abrupt shadows.
These signals combine composition, illumination, compression and any
in-camera or editorial processing. No known-reflectance stationary patch
allows recovery of shutter or controller gains. Two constraints are useful.
Protect extended highlights while allowing small specular cores to clip.
Let the median move with the scene, especially when looking towards the
dark cabin interior.

## 6. How should the shutter follow sunlight and shade?

### Calibration, timing and controls

Use the [IES solar illuminance](https://ies.org/definitions/extraterrestrial-solar-illuminance-constant/)
of 133.1 klux normal to the beam above the atmosphere. Divide by the
photopic luminance of the scene's extraterrestrial solar tint to obtain
the scale from normalized radiance to cd/m². The incident meter begins
with horizontal direct irradiance and π times the atmosphere's approximate
diffuse radiance. Clouds, terrain occlusion, the cockpit and glass can
alter what the lens sees. The reflected meter below corrects for these.
Uncertainty remains in the absolute calibration of the RGB atmosphere.

[Filament's exposure implementation](https://github.com/google/filament/blob/main/filament/src/Exposure.cpp)
gives the relations below for aperture number N, shutter t in seconds,
sensitivity S, illuminance E and luminance L. The 1.2 factor includes
typical lens and sensor attenuation. The neutral reference is
12.5 / (100 × 1.2) or 0.10417 of saturation.

```text
EV100 = log₂(N²/t × 100/S)
EV100 incident = log₂(100 E / 250)
EV100 reflected = log₂(100 L / 12.5)
saturation luminance = 1.2 × 2^EV100
```

[Contemporary action camera specifications](https://www.dji.com/osmo-action-5-pro/specs?set_region=US)
support f/2.8, ISO 100…51200 and 1/8000 s through the frame interval.
Our virtual 60 Hz camera uses a 1/60 s upper limit even when display
refresh differs. This is a design convention for the recorded look.
The simulation and rendering continue at full rate. Hold ISO 100 until
the shutter reaches its longest duration. Increase ISO only when needed.
At 100 klux the incident exposure is 196 μs, ISO 100. In the engine's
established exposure units the equivalent multiplier is 5.935.

- Set `scene.sensor.automatic = true` for the moving camera. The default
  preserves explicit `Light::exposure` for repeatable test shots. The
  old middle-grey input of 0.18/0.82 stays fixed for comparisons.
- `sensor.compensation` is in stops. Positive values brighten the view.
- A positive `sensor.shutter` in seconds fixes the duration in the allowed
  range, with a virtual neutral-density filter preserving the target in
  bright light. Its transmission, ISO, gain and shutter are available
  in `renderer.optics.exposure`. In manual mode the display multiplier
  remains authoritative even if it exceeds the modeled sensor limits.
- `lens.offset.z` carries exposure seconds to the blades and camera effects.

[libcamera's exposure controller](https://docs.libcamera.org/master/internal-api/classlibcamera_1_1ipa_1_1AgcMeanLuminance.html)
uses a mean and a second stage constraining sections of a histogram.
[Epic's exposure algorithm](https://www.unrealengine.com/tech-blog/how-epic-games-is-handling-auto-exposure-in-4-25?lang=en-US)
uses a steady slew outside a small error band and exponential settling
inside it. [Adaptive metering research](https://arxiv.org/abs/1803.02269)
highlights latency and convergence. Here the GPU measures **unexposed**
radiance. Delayed observations carry no dependency on the current gain.

The first controller used the geometric mean of the middle 80% of reflected luminances.
It took one third of its log deviation from the incident meter, preserving
the differences between dark airframe, snow and average ground. It protected
the geometric mean of the 96th through 99.5th percentiles at 80% of
saturation, allowing sparse direct glints above it. It limited the reflected
correction to two stops either way. These are engineering choices, kept
identical across all scenes and checked against independent poses. No
absolute exposure or controller constants can be recovered uniquely
from the compressed DVIDS material.

The controller changes EV at up to 4 stops/s entering bright light
and 2 stops/s entering darkness. Within a stop, switch to an exponential
with matching derivative. Integrate both parts analytically and clamp
the target to achievable shutter and gain so it can immediately recover
from prolonged darkness. On cuts, begin with incident light and discard
old readings. The CPU test measured exactly 3.632121 stops of change
two seconds into a four-stop darkening step, to 1e−10 EV at 24, 30, 60,
75, 120, 144, 240, 360, 500 and 1000 Hz. The Vulkan test visits both
frame slots, changing a uniform target from neutral to −3 EV to +3 EV.
It measured gains of +0.89634 and −0.99301 EV after 70 and 90 displayed
frames respectively at 60 Hz, then recovered the initial value on reset.

### How many samples does the meter need?

The [NVIDIA discussion of lattice sampling](https://developer.nvidia.com/blog/rendering-in-real-time-with-spatiotemporal-blue-noise-textures-part-2/)
and [PBRT's treatment of discrepancy](https://pbr-book.org/4ed/Sampling_and_Reconstruction/Further_Reading)
motivated testing both structured and rotated point sets. A regular
64 × 32 grid poses a problem when a horizontal sliver of sky intersects
the frame. It can miss that sliver or find an entire row. Keep 2048
strata but require distinct fine rows and columns. For a cell (x,y),
use fine coordinates

```text
X = 32 x + (p y mod 32)
Y = 64 y + (q x mod 64)
uv = ((X,Y) + ½) / 2048
```

Odd p and q guarantee one point per fine row and column. The worst-case
horizontal-edge discrepancy in the continuous domain drops from 1/64
to 1/4096. Use the same arbitrary-edge integral as in section 1 to rank
the 512 admissible step pairs for 16:9. [The exact search](strata.cpp)
groups all sample pairs by cell displacement. For each displacement
there are only two possible inner offsets per axis. This reduces the
pairwise calculation from quadratic to linear in the sample count.
The best pair in this family, (29,23), has arbitrary-edge root error
0.0009385. The unconstrained regular grid does a little better at
0.0008926 on that average, despite its large horizontal-edge worst case.
Bilinear samples leak extremely bright sparkles into dim regions.
Read the actual nearest texel for the selected point instead.

[Dense comparison](meter.cpp) runs the full 3D renderer, sorts **every**
linear luminance and computes the exact continuous percentile means.
Compare with one GPU histogram of the same view. For measurement, a
fixed 1/120 s shutter with variable ND avoids saturation of the shutter
controller itself. The test visits nine poses, each with eight sun
elevations from −2° through 68°. They include direct solar glare through
the airframe view, the cockpit, dark slopes, aerial views and sky.
The first 72 tests below used 640 × 360 on the early renderer.

| Pattern | RMS EV | p50 absolute | p95 absolute | Worst absolute |
|---|---:|---:|---:|---:|
| Regular, bilinear | .09638 | .00248 | .16367 | .50580 |
| Regular, nearest | .06251 | .00117 | .13361 | .32257 |
| R2 within strata | .01789 | .00167 | .04910 | .10455 |
| Hammersley | .01626 | .00131 | .04707 | .07885 |
| Rank-one, step 1265 | .03162 | .00120 | .08566 | .18045 |
| Latin (21,39) | .01233 | .00072 | .02918 | .06130 |
| Latin (29,23) | .02227 | .00095 | .06130 | .11325 |

Repeating on a further 72 views at 768 × 432, changing pitch, bearing,
roll and solar elevation, gives .006981 RMS EV for the analytically
selected pair and .021270 for (21,39). The second set's p50/p95/max for
(29,23) are .00160/.01597/.03251 EV. This reversal is a reason to keep
the analytical design and test other scenes. The quoted errors measure
sampling and quantization relative to this metering policy. They cannot
establish an artist's preferred target EV.

```sh
c++ -O3 -std=c++20 research/optics/strata.cpp -o build/strata
build/strata
make -f Makefile -f research/optics/quality.mk build/optics-meter
build/optics-meter 640
build/optics-meter 768 extra
```

The [GPU meter](../../shaders/optics_meter.comp) dispatches one 128-thread
group. It reads 2048 RGBA16F texels, 16 KiB of payload before cache-line
and tile overhead. Accumulate in 256 bytes of shared memory. Splat each
sample linearly between adjacent quarter-stop bins, conserving the exact
integer weight. The sole output is a 256-byte histogram per frame slot,
512 bytes in total, mapped coherent with a shader-write to host-read
dependency. The CPU consumes it after the ordinary reuse fence of that
slot. There is no synchronous wait, full-size readback or allocation in
the flight loop. Two slots mean two frames of observation latency.
Manual mode skips this dispatch.

The private RTX 4060 Laptop measurement at 1920 × 1080 with automatic
exposure, 720 frames after 180 warmup, gave 0.0110/0.0123/0.0129 ms
p50/p95/p99 for the meter and 0.2021/0.3573/0.5999 ms for the resolve.
GPU total median was 0.8534 ms with 889.0 actual FPS headless. Whole
recording and submission took 0.1412/0.3633/2.1567 ms on the CPU.
The busy host causes substantial timing tails. This isolated renderer
snapshot predates the new sky, aircraft and scene geometry. The
research readback pass is excluded from all these timings.

### Which meter should win when the sky and terrain disagree?

The first controller underexposed terrain under large cloud decks. A
uniformly shaded 15.7% reference surface at −3 stops gained one stop of
compensation at equilibrium. The incident reading above the clouds had
twice the influence of the land actually seen by the camera.

The revised controller uses three EV estimates relative to the incident
meter. The mean log luminance of the central 80% gives a reflected grey
estimate `m`. The brightest broad area (96th…99.5th percentiles in log
space) gives `b`. Under a locally diffuse reflection model a 90% white
surface is `log₂(.90 × 250 / (π × 12.5))` stops above the 15.7% card.
Subtract that difference from `b` to obtain a third illumination
estimate `w`. These estimates can all be biased. Snow, the sun, the sky
and a dark panel are common counterexamples.

Minimize the sum of three [Huber losses](https://doi.org/10.1214/aoms/1177703732)
with a one-stop threshold, one per estimate. For ordered readings
`x ≤ y ≤ z` corresponding to `{0, m, w}`, the derivative is the sum
of the three residuals each clipped to [−1, 1]. Solving for its zero
gives the following constant-time expression.

```text
lower = min(y, (y + z − 1)/2)
upper = max(y, (y + x + 1)/2)
result = clamp((m + w)/3, lower, upper)
```

Clamp that result to the interval spanned by the incident and grey
estimates. Protect broad highlights at 80% of nominal saturation. The
final metering range is −3 to +2 EV relative to incident, retaining
the finite shutter and sensitivity bounds. The choice of limits, a
nominal white reflector and the percentile intervals are approximations.
This method uses the same small histogram and controller for all scenes.

The dense reference in [meter.cpp](meter.cpp) independently solves
the robust objective by bisection. The 2048-sample production shader
and analytic solution measured the following deviations. The renderer
changed between the initial sampling experiment and this one.

| Views | EV bias | RMS | p50 absolute | p95 absolute | maximum |
| --- | ---: | ---: | ---: | ---: | ---: |
| 72 at 640 × 360 | .00207 | .01531 | .00659 | .03920 | .06130 |
| 72 perturbed at 768 × 432 | .00675 | .01931 | .00745 | .04686 | .08199 |

## 7. What response should a grey step wedge have?

Modern [ACES 2](https://docs.acescentral.com/system-components/output-transforms/technical-details/tone-mapping/)
separates tone mapping from chroma and gamut compression. Its reference
rendering has a different [grey target](https://docs.acescentral.com/background/about-rendering/)
from this SDR video camera. [Khronos PBR Neutral](https://github.com/KhronosGroup/ToneMapping/blob/main/PBR_Neutral/README.md)
prioritizes product colour reproduction. [AgX](https://docs.darktable.org/usermanual/development/en/module-reference/processing-modules/agx/)
controls the slope and asymptotes of a contrast curve. For an empirical
response use the measured digital channels in Columbia's
[Database of Response Functions](https://www1.cs.columbia.edu/CAVE/software/softlib/dorf.php).
[Grossberg and Nayar](https://www1.cs.columbia.edu/CAVE/publications/pdfs/Grossberg_PAMI04.pdf)
describe the collection. This is a useful shape prior. A modern camera
may apply content-dependent processing which the static curves lack.

[response.py](response.py) selects all 26 measured digital channels
marked `mlab-lin-lin` from the 201-entry archive. Assume a common sRGB
output and align the unknown exposure scales at display-linear 18%
grey, code 117.65 in full range 8-bit. Compute the median code at each
of 65 brightness levels, −6 through +2 stops in 1/8-stop increments.
Retain the existing grey input `G = .18/.82` so measurements on either
side remain comparable. Fit one nonnegative parameter `a` with that
anchor enforced algebraically. For nonnegative exposed light `x` set

```text
D(x) = x(x + a) + B
B = G + a
F(x) = x(x + a)/D(x)
```

This function starts at black, has finite slope there, increases
monotonically and approaches white without a hard shoulder. Minimum RMS
is at `a = .0335`. Minimum mean absolute error is at .0313. The log-log
slope of the selected curve at grey is 1.53143, and nominal sensor
saturation at 9.6 × G gives code 248.95.

| Response | −6 | −4 | −2 | 0 | +1 | +2 | RMS codes | MAE codes |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Aligned median | 1.9 | 8.1 | 37.9 | 117.6 | 182.4 | 230.1 | | |
| Previous x/(1+x) | 11.2 | 30.8 | 64.5 | 117.6 | 150.0 | 182.0 | 24.21 | 21.59 |
| F(x) | 1.6 | 8.4 | 37.4 | 117.6 | 179.0 | 225.9 | 2.23 | 1.59 |

18 of the 26 channels are from a single DSCS315 group. RMS against
each group's own median is 2.91 codes for DSCS315, 6.56 for FP2900,
6.26 for Optura, 22.13 for the single Sony outlier. The fit measures a
particular archive, with no claim of recovering the camera curve of
any submitted photo or military footage. The game ships no source curves.

```sh
mkdir -p .cache/optics
curl -fsSL https://www1.cs.columbia.edu/CAVE/software/dorf/response/dorfCurves.zip -o .cache/optics/dorf.zip
python3 research/optics/response.py
```

## 8. How much chroma survives a bright light?

[ACES 2 chroma compression](https://docs.acescentral.com/system-components/output-transforms/technical-details/chroma-compression/)
and [filmic RGB](https://docs.darktable.org/usermanual/development/en/module-reference/processing-modules/filmic-rgb/)
distinguish tone scale from colourfulness. Applying the measured response
to each display primary separately causes large hue rotations. Scaling
all channels by luminance alone can let a saturated light reach infinite
brightness with a completely unresponsive primary. Both matter in flight
when sunlight catches paint or tinted glass.

Use a measured camera profile as a proxy for the overlap between sensor
channels. The daylight matrix C comes from inverting `cam_to_srgb_2` in
[GoPro's published GPR reference camera](https://github.com/gopro/gpr/blob/446c736a38fb14f51343605c0780d347dc602f89/source/lib/gpr_sdk/private/gpr_profile_info.cpp).
The rows each sum to one. The profile includes colour corrections, so the
overlap is an approximation to physical spectral sensitivities. In
particular, the camera model and profile used to make the military videos
are unknown.

For an exposed signed linear RGB sample `x` form `u = min(Cx)` and
`v = max(Cx)`. Pass the extreme camera channels through F. Interpolate
the remaining channel along the same secant. The transformation back
to display primaries simplifies because a common affine map commutes
with the inverse camera matrix. For `0 ≤ u ≤ v` this gives

```text
k = B(u + v + a) / (D(u) D(v))
result = F(v) + k(x − v)
```

The closed form is well behaved on neutrals where `u = v`. For signed
inputs extend F to zero below black, shrinking k by the corresponding
fraction of the interval. Scale an out-of-gamut result around its minimum
or maximum only when needed. This keeps linear RGB hue angle. Perceptual
hue is a different quantity, especially at very low light.

### Check the saturation against real surfaces

[charts.py](charts.py) integrates spectral reflectances with the
[CIE 1931 observer](https://cie.co.at/datatable/cie-1931-colour-matching-functions-2-degree-observer)
and [standard daylight D65](https://cie.co.at/datatable/cie-standard-illuminant-d65).
[N. Ohta's tabulation and two independent measurements](https://github.com/shshin1210/Classic-ColorChecker)
supply three 24-patch charts. For the latter, divide each measured test
radiance by the Spectralon reference signal at that wavelength. Restrict
to the shared 380…780 nm range and normalize each channel by the perfect
diffuser. Use the incident meter and a Lambertian 15.7% neutral.
[Imatest's colour method](https://docs.imatest.com/25.2/colorcheck)
uses mean measured chroma divided by mean ideal chroma, and reports
110–120% as common for compact cameras. Here the ratio uses the 18
coloured patches in D65 CIELAB. The second number in each cell is mean
Euclidean a*b* error, excluding lightness. These comparisons concern
SDR rendering in a nominal daylight scene.

| Method | Ohta | Large chart | Small chart |
| --- | ---: | ---: | ---: |
| Previous x/(1+x) | 82.82% / 8.74 | 85.96% / 7.09 | 85.45% / 6.73 |
| Per-primary F | 126.31% / 13.49 | 129.94% / 13.87 | 133.23% / 14.05 |
| Independent camera channels, invert C | 133.54% / 16.10 | 138.05% / 16.99 | 142.39% / 17.49 |
| Common secant k | 130.51% / 14.24 | 136.04% / 15.80 | 141.19% / 16.73 |
| Ratio limit about luminance, 80% | 109.31% / 4.71 | 111.01% / 5.02 | 111.92% / 4.86 |
| Ratio limit about v, 80% | 112.56% / 6.07 | 114.69% / 6.40 | 115.75% / 6.34 |
| Ratio limit about v, 90% | 110.22% / 5.02 | 111.70% / 5.12 | 112.71% / 5.11 |

When `k` would amplify relative chroma, move 80% toward preservation of
channel ratios about `v`. The brightest camera channel stays anchored.
The expression `k += .8 min(0, (v + a)/D(v) − k)` reuses the reciprocal
already computed. This puts all three measured charts near the middle
of the compact-camera range, with a larger colour error than the more
neutral 90% setting. It also avoids an extra luminance division and the
small component reversals observed with a pivot on luminance. The
setting was chosen using physical charts independently of the scenes.

[chroma.py](chroma.py) sweeps 360 hues, three saturation levels and
272 exposure steps of 1/16 stop. In 293,760 samples, the 95th percentile
linear RGB hue deviation was 45.83° for per-primary response, 23.39° for
independently processed camera channels and below 0.0001° for the common
secant and final 80% version. Measure only when the mapped opponent
magnitude exceeds .02. The smallest final channel across all fully
saturated inputs at +10.9375 EV was .999425. No channel dropped with
increasing exposure on this sweep. The luminance-pivot version's largest
drop was .000586.

```sh
cd .cache/optics
curl -fsSLO https://files.cie.co.at/CIE_xyz_1931_2deg.csv
curl -fsSLO https://files.cie.co.at/CIE_std_illum_D65.csv
base=https://raw.githubusercontent.com/shshin1210/Classic-ColorChecker/main
curl -fsSL "$base/MacbethColorChecker%203.csv" -o checker.csv
curl -fsSL "$base/big_small_colorchecker.xlsx" -o checker.xlsx
cd ../..
python3 research/optics/charts.py
python3 research/optics/chroma.py
```

### Quantization across GPUs

The [Vulkan fixed-point conversion rules](https://docs.vulkan.org/spec/latest/chapters/fundamentals.html)
allow implementation variation near integer boundaries. With the
existing noise applied directly in normalized coordinates, the largest
observed deviation from the double-precision response over 11,297
signed RGB brackets was 1.0422 code values on the NVIDIA device,
.9983 on AMD. Explicitly quantizing `floor(255 × encoded + dither)`
with the same zero-to-one threshold brings both to .9983. The test
includes neutral, saturated and signed values over 28 stops, computes
secants independently from their endpoints, and excludes no colours.
The revised asynchronous step measured +2.23407 and −.71934 EV, with
unchanged reset behaviour and 1/255 maximum moving-silhouette trail on
both devices under synchronization validation.

[invert.py](invert.py) provides an independent diagnostic for photographs.
Invert F analytically at the maximum camera response, solve the minimum
by bisection and undo the common secant. Check the forward transform to
absolute error below 1e−8. Exclude pixels where any colour is clipped.
The result is the linear radiance that would reproduce that JPEG colour
**under this virtual camera**. Unknown white balance, tone curves,
localized processing, exposure and haze limit physical interpretation.
