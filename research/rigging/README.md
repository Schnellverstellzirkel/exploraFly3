# Wyvern S.4 external fittings

The exterior fittings are original procedural geometry for the aircraft in this
game. No image, plan or mesh from outside the game is shipped or sampled by
the renderer. Positions are in airframe metres, right, forward and up from
the same datum as [the main aircraft](../wyvern/README.md). These are visual
estimates for a game. No operational or restoration accuracy is implied.

## Which objects belong on this aircraft?

The [1955 pilot's notes, A.P. 4272C-P.N.](https://www.scribd.com/document/649634498/Westland-Wyvern-Pilot-s-Manual)
describe the pilot's separate navigation, identification, formation and resin
lamp controls, pressure-head heating, radio equipment and cameras. See Part I,
particularly §§42–43 and 50–52 and the F24 cameras entry. The latter describes
the optional pair of vertical cameras and their removable covers.
The [National Aerospace Library record](https://raes.soutron.net/Portal/Default/en-GB/RecordView/Index/53896)
identifies the Air Ministry's second edition. The scan has OCR errors. I used
the equipment names and photographs together.

The [1997 cutaway by Mike Badrocke](https://aviadejavu.ru/Images6/AN/AN97-1/34-1.jpg)
locates the starboard navigation and trailing lamps near callouts 40–42, the
spine light, aerial and static ports near 91–93, rear lights near 106, two ventral
aerials near 112, downward lamps and camera pair near 126–127 and the port
lights and pressure head near 151–157. The [accompanying captions](https://aviadejavu.ru/Site/Arts/Art62350.htm)
identify the airframes. Small details vary with the individual aircraft and date.

* [VZ749 airborne](https://i.pinimg.com/originals/06/25/93/0625935f5c374f888200f94e2defb7dc.jpg)
  shows the short, inclined whip and a T beneath the stabilizer, just inboard
  of the finlet. This is the aircraft coded 272 selected for the game's livery.
  Photographer unknown on this mirror. I found no clear evidence of a long
  wire running to the fin on that flight. The [Eagle deck photo](https://aviadejavu.ru/Images6/MI/MI98-2/47-2.jpg)
  shows why a visually heavy mast would be misleading.
* The [VZ788 colour photograph](https://aviadejavu.ru/Images6/MY/MY98-9/13-6.jpg)
  and [VZ765 folded port wing](https://commons.wikimedia.org/wiki/File:Westland_Wyvern_S.4_VZ765_%27181%27_Stretton_25.06.55_edited-2.jpg)
  show a compact dark fitting beneath the roundel. A [carrier landing photograph](https://aviadejavu.ru/Images6/MY/MY77-7/47-1.jpg)
  confirms a short vertical mount. A long boom protruding ahead of the wing
  would conflict with these references.
* The [S.4 upper and lower plans from 1977](https://aviadejavu.ru/Images6/MY/MY77-7/51-1.jpg)
  show the two large round vertical camera apertures with three much smaller
  lights arranged in a triangle between them. The dark narrow shapes
  protruding behind the inboard flaps appear on the upper surface.
* [The 1998 three-view](https://aviadejavu.ru/Images6/AE/AE98-3/51-2.jpg)
  shows a clear rear spine lamp and an inclined short aerial. The tailplane
  marks on top views can be mistaken for the ventral aerials. I used the
  actual underside photograph for their stations.

## Check the small landmarks independently

[locations.py](locations.py) uses eight hand-read anchor points from the
[648 × 564 underside view of WN334](https://aviadejavu.ru/Images6/MY/MY96-11/11-2.jpg).
A seven-parameter pinhole fit estimates heading, pitch, roll, range, focal
length and principal point. No target fitting is an anchor. The residual is
4.51 pixels RMS per coordinate. Intersect each marked ray with a plane at
the assumed fitting height, vary that height by ±100 mm, and refit eight times
with one anchor omitted. The ranges measure sensitivity to those choices.
The photograph is of a different S.4 and lens calibration is unavailable.

| Target in image | Recovered x extent (m) | Recovered y extent (m) | Model station (m) |
|---|---:|---:|---:|
| Port T (569, 252) | −1.83 to −1.62 | −6.27 to −6.14 | −1.72, −6.19 |
| Starboard T (565, 391) | 1.58 to 1.84 | −6.26 to −6.15 | 1.72, −6.19 |
| Pressure head area (268, 112) | −5.00 to −4.77 | −0.07 to 0.02 | −4.76, −0.018 at the elbow |
| Lower ID group (449, 333) | −0.11 to 0.10 | −3.88 to −3.73 | 0, −3.80 |
| Port fairing tip (355, 233) | −2.31 to −2.12 | −1.85 to −1.73 | −2.15, about −1.68 |
| Starboard fairing tip (357, 406) | 2.01 to 2.25 | −1.76 to −1.63 | 2.15, about −1.68 |

The apparently tiny T-shaped bars are far enough outboard to disambiguate
their span station from the inboard marks in the line drawing. For the
pressure head, the folded wing of VZ788 gives a better view of the stem's
base than the underside of WN334. The two flap fairings use a symmetric
placement on the game wing. Errors of a few pixels in the hand-read points can shift a location
by a decimetre or more. Fasteners, tapers, static port shapes, aperture size,
filter order, and clearances are reconstructions. I did not infer the locations
of optional or internal sets from the pilot's switch list alone.

The second calculation in [locations.py](locations.py) inverts a
[plane homography](https://docs.opencv.org/4.x/d9/dab/tutorial_homography.html)
on the [folded port wing of VZ788](https://aviadejavu.ru/Images6/MY/MY98-9/13-6.jpg).
The anchors are the four panel corners and the inner aileron break. Treating
the panel as flat leaves 16 mm RMS per coordinate on those five anchors.
Omitting a single corner can move the absolute roundel estimate by 0.72 m.
The **offset between the probe and centre of the roundel** is much better
constrained. The attachment point is between 66 mm inboard and 33 mm
outboard and 110–152 mm aft. The game places the stem 152 mm aft of the
lower roundel at the same span station. The distance from stem to tip
reads as 268 mm using the local chord scale, compared to 279 mm on the
model. Method limits include probe stand-off, panel thickness and parallax.

The initial black F24 windows produced two extra dark spots 13 pixels
wide in the [independently registered WN334 view](../empennage/registration.py).
WN334 shows three smaller spots. VZ749 shows only a small dark mark from
the side. In light of the manual's camera-cover description I modelled pale,
removable covers and retained the three identification lamps. Projecting
the 102 mm bezels with our independent fit gives a 4.7 pixel chordwise
diameter at (445.6, 333.4), (451.4, 330.9) and (451.4, 336.0). This is within
a few pixels of the visible group. The photographs cannot establish which
cameras were installed beneath the covers.

## Geometry and light transport

`fly::wyvern::rigging(Builder&)` appends the fittings to the existing indexed
mesh. A small lathe welds the rings, shares one vertex at each pole and can
turn back inside a rim. This gives the stainless tip a dark recessed bore.
The port and starboard wing lenses follow the existing twisted, tapered section.
The edge of each cover meets a continuous raised seal with the same boundary
samples. The ventral camera and identification ports are curved onto the
fuselage and use the inverse transpose of that displacement for their normals.
The wing and body supports use the loft accessors so that changes to section
ordinates relocate their fittings. Rear lamps sit below the movable rudder.

`shaders/rigging.glsl` supplies the BEACON response inside the opaque pass.
The three steady position lamps are on. Identification, resin and formation
lamps are off. [This historical formation training chapter](https://scottbouch.com/rtfm/uk/sequential/ap/129/v2/al4/ap129-v2-p2-s4-c10.pdf#page=10)
and [archive testimony](https://ibccdigitalarchive.omeka.net/collections/document/8746)
explain the low intensity of resin lamps, which were intended for nearby
aircraft. The [1953 US civil light distributions in figures 4b–18 and 4b–19](https://www.govinfo.gov/content/pkg/FR-1953-12-30/pdf/FR-1953-12-30.pdf#page=47)
supply an approximate period reference for the red and green side sectors
meeting the rear at 110°, and the directional falloff. I have no measured
S.4 lamp photometry. A [1957 British Mazda catalogue](https://www.lamptech.co.uk/Documents/Catalogues/AEI-Mazda%20-%20Catalogue%20-%201957%20UK.pdf#page=54)
illustrates a contemporary incandescent navigation bulb.

The wing cover displaces the incident ray through an assumed 4 mm of clear
acrylic. The distance from the ray to a recessed emitter determines the core
and reflected cup. Their Gaussian profiles use a pixel variance estimate with
the amplitude scaled by the reciprocal increase in variance, so a change of
resolution does not arbitrarily multiply source energy. The additional
roughness term is a curvature approximation motivated by [Tokuyoshi and
Kaplanyan's projected-space filtering](https://www.jcgt.org/published/0010/02/02/).
It reuses the position footprint already available in the hull shader. This
is a local cover model. It does not scatter light onto neighboring surfaces.


## Motion and subpixel geometry

A 6.4 mm tip at 17 m with a 1,304 pixel focal length is only 0.49 pixel
wide. A single visibility test can miss the whole shaft. Two ways to handle it
were evaluated on the engine.

* The regular path builds an opaque, tapered eight-sided shaft and uses the
  airframe motion transform and history resolve. It casts a shadow.
* An optional path keeps the socket opaque and rasterises a guard box for
  the shaft. Its independent draw uses the same scene and geometry bindings,
  the same vertex shader and one additional pipeline. It allocates no new
  per-frame images, texture assets or geometry uploads. This remains a
  **private integration result** while the regular path is active.

[NVIDIA's prefiltered line method](https://developer.nvidia.com/gpugems/gpugems2/part-iii-high-quality-rendering/chapter-22-fast-prefiltered-lines)
suggests conservative raster support and edge-distance filtering.
[Unigine's thin geometry approach](https://developer.unigine.com/en/docs/latest/content/thin_geometry/?lang=en)
uses enlarged support and attenuated opacity.
[Correlation-aware semi-analytic visibility](https://research.nvidia.com/sites/default/files/pubs/2018-08_Correlation-Aware-Semi-Analytic-Visibility/CorrelationAwareVisibility_AuthorsVersion.pdf)
describes the need to consider multiple occluding primitives together.
[Yang et al.](https://research.nvidia.com/labs/rtr/publication/yang2020survey/)
provide a useful decomposition of the history-reuse problem. This engine
already runs a single-sample depth buffer. The analytical approximation
here addresses the isolated tapered whip. The studs, foreground occlusion
and T aerial junctions still use one sampled depth per pixel.

The guard box stores its local diagonal in the vertex normal. Interpolation
recovers a point relative to the centreline. From there the fragment shader
can undo camera jitter, choose the local radius, and project the pixel
square onto the line normal. The projected coordinates are a sum of two
uniformly distributed variables. Their density has a flat centre and linear
ramps. The difference of two cumulative values integrates the coverage.
The first moment locates the covered centroid for lighting. This matters
when the centre ray misses a narrow strand. Against independent polygon clipping
of 50,080 synthetic square pixels, the double-precision version of the
shader formula gave maximum coverage error 0.00050 and RMS 0.00000556.
The near-axis minimum ramp width accounts for the nonzero error. The
first-moment maximum error was 0.000126 pixel times area. This checks
the equations independently of GPU interpolation. Conservative reversed-Z depth
uses the reconstructed surface, so the 50 mm guard need not occlude the socket.

A first experiment blended this result with the glass. It preserved the depth
of the distant background, and its motion transform left trailing artefacts
behind the whip. [Vulkan dual-source blending](https://docs.vulkan.org/refpages/latest/refpages/source/VkPhysicalDeviceFeatures.html)
allowed writing a separate marker but needs an optional GPU feature. The final
experiment instead used the regular colour factors and zero for both alpha
factors on a dedicated 36-index draw. HDR alpha zero labels this centred,
prefiltered sample. The resolve skips reconstruction on it and rejects
history from that pixel. Ordinary glass still preserves the previous depth.

### Measurements

[The motion test](motion.cpp) renders 192 × 128 views at the same focal
length in pixels as the larger cameras. Twelve warmup frames precede eight
measured frames. Each reference pixel averages 25 independently offset
**scene-linear** samples in an RGBA32F accumulator [before camera
response and display encoding](integral.comp). Averaging the already
developed pixels gave a different answer on bright sky. The reference
records the actual opaque mesh in each pose. It is a spatial reference
with fixed frame time and no additional shutter samples. A 2.5 pixel radius
around the projected segment admits the wire and some background. The
lamp uses 6 pixels. RMS is the error in 8-bit Rec.709-weighted display
luma. Delta is the RMS difference of consecutive errors at the same pixel,
within the current mask. Both are lower for a better reconstruction.

| View | Centred opaque RMS | Temporal opaque RMS / delta | Temporal analytical RMS / delta |
|---|---:|---:|---:|
| Side, static, 17 m | 59.35 | 18.70 / 5.34 | 2.95 / 0.05 |
| Side, moving, 17 m | 58.84 | 20.85 / 23.88 | 3.11 / 3.04 |
| Quartering, 39 m | 48.75 | 14.10 / 16.74 | 8.82 / 13.22 |
| Fin framing, 465 px focal length | 17.11 | 12.29 / 13.57 | 11.10 / 10.35 |
| Port T aerial | 8.70 | 7.17 / 7.57 | 7.17 / 7.57 |
| Pressure tube | 18.62 | 12.03 / 13.06 | 12.03 / 13.06 |
| Wingtip lens | 8.25 | 6.60 / 4.84 | 6.60 / 4.84 |
| Side over ground, 112 m/s | 59.00 | 21.66 / 24.91 | 2.90 / 5.66 |
| Fin framing, 930 px focal length, 112 m/s | 17.40 | 10.08 / 10.06 | 9.45 / 9.84 |

The motion cameras drift and bank relative to the body. The last two also
translate the whole airframe by 112 m/s at 240 Hz. The three unchanged
rows are controls. The largest residuals in this test are the distant mast
and pressure tube. At long range the socket and terminal occupy part of
the mask. The 25-point reference also undersamples very narrow limits.
The analytical shaft has no shadow caster above the nut. Its circular model
and filtered highlights differ from the octagonal reference mesh, especially
in close views. The method is approximate near axial views and beyond the
guard's finite filter support.

### Mesh and time budget

The physical hardware has 2,055 vertices and 3,082 triangles. It occupies
135,624 bytes in the aircraft buffers, using 48-byte vertices and 32-bit
indices. The prefiltered variant replaces eight net shaft vertices with the
eight corners of a box. There is no per-frame CPU mesh build. On a
Ryzen 7 7840HS, 1,024 builds reusing preallocated vectors after 24 warmups
took 117.04 / 122.73 / 246.10 µs median / p95 / p99 on one CPU before
the final analytical transverse slope simplification.

[The stage timing test](bench.cpp) used Vulkan timestamps on a GeForce
RTX 4060 Laptop GPU. These are full stage times in microseconds on the
same 1920 × 1080 development build, with 40 warmups and 160 samples
per pass. The table shows both runs in ABBA order. Only the fittings
changed. The no-fittings case keeps the shader.

| Configuration | Chase shadow p50 / p95 / p99 | Chase draw | Fin shadow | Fin draw |
|---|---:|---:|---:|---:|
| Empty A | 49.92 / 57.92 / 61.22 | 115.71 / 119.81 / 148.48 | 50.24 / 56.83 / 209.09 | 223.23 / 252.93 / 564.22 |
| Physical A | 52.67 / 61.44 / 343.62 | 123.90 / 126.98 / 130.05 | 52.10 / 58.88 / 311.46 | 232.45 / 253.95 / 269.31 |
| Physical B | 52.61 / 61.79 / 301.60 | 123.90 / 128.00 / 156.67 | 51.94 / 62.62 / 304.54 | 233.47 / 247.81 / 273.41 |
| Empty B | 50.59 / 59.33 / 173.95 | 117.76 / 120.83 / 154.62 | 50.40 / 55.52 / 57.76 | 221.18 / 236.54 / 254.98 |

The two-run average median increase was 7.17 µs in chase draw, 10.76 µs
in fin draw, and 2.39 / 1.70 µs in their shadow passes. In a separate
private paired run of the optional line draw, the median draw changed
from 122.88 to 123.90 µs and 226.30 to 228.35 µs. Resolve medians were
207.87 and 206.85 µs on both views. The small differences are comparable
to rounding and run variation. Draw p99 was 159.74 to 353.28 µs in chase
and 262.14 to 291.84 µs on the fin. Contention produced long and variable
tails in both configurations, so these results do not isolate p99 cost.
The world uses terrain adapted from © Kartverket under CC BY 4.0, as
described in [the asset sources](../../assets/SOURCES.md).

## Reproduce

From the repository root with the usual engine prerequisites, plus NumPy
and SciPy for the optional station check, run the following.

```sh
python3 research/rigging/locations.py
make -j2 -f Makefile -f research/rigging/lab.mk BUILD=build-rigging \
    build-rigging/rigging build-rigging/rigging-cost build-rigging/rigging-empty \
    build-rigging/rigging-motion build-rigging/rigging-reference
build-rigging/rigging time
build-rigging/rigging-empty
build-rigging/rigging-cost
tools/validate build-rigging/rigging-reference 5 -1 write build-rigging/spatial.bin
tools/validate build-rigging/rigging-motion 5 -1 read build-rigging/spatial.bin
```

The geometry test checks bounds, winding, finite unit normals, material
continuity, preservation of builder state, navigation sector placement,
contact at the cover perimeters, the pressure tube bore and the conformal
camera covers. The separate reference binary forces the physical shaft.
The motion binary uses the configured airframe path. Both should match
when the physical shaft is selected. Regenerate the reference when the
mesh, camera, shaders, exposure or test views change.
