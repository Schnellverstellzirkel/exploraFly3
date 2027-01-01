# Fractured blocks at ground level

At the 85bbbb4 heath pose a 3.71 m loose stone lay across a slope. A
single flat face accounted for 89.9% of its exposed silhouette when cut at
the local tangent. The backlit face read as a black rectangle
on this build and on 56196c0 and 118a3ce. A pigment change alone would
leave its silhouette intact.

The following measurements cover the initial geometry and lighting
revision. See [grazing views and contact filtering](filtering.md) for
the subsequent sampling changes and updated measurements.

## Shape and support

[Wegner et al., Table 4](https://nhess.copernicus.org/articles/21/1159/2021/index.html)
report a median long to short axis ratio of 2.63 and mean of 2.87 for
their ZBT site. Its slated gneiss and metamorphic granite offer an Alpine
analogue. [Matthews and Mourne](https://doi.org/10.1177/09596836241296068)
describe weathered and recently exposed blocks in upper Jostedalen. The
[Shetland comparison of volume measurements](https://doi.org/10.1002/esp.70436)
found LiDAR volumes up to 37% below estimates from field dimensions.
Gross axes alone give little information about how a stone sits.

[Mechanical weathering](https://diglib.eg.org/server/api/core/bitstreams/d75c788a-9594-46c1-987c-3f815e4ce265/content)
and [fragment shape](https://www.nature.com/articles/srep09147) inform
the [generator](../../engine/shoreflora_mesh.cpp). Six primary cuts and
eight oblique planes intersect in 24 corners. Independently perturb the
planes, reducing that perturbation if a fourth face would clip an incident
triple. A projective deformation preserves the planar faces during taper.
Apply oblique strain and rotation. Centre the volume using signed tetrahedra
and limit the lift so a vertical through the centre of mass still reaches
the embedded section for every permitted slope up to grade 1.3.

[profile.py](profile.py) measures an approximate oriented bounding box
over supporting normals and all projected point pairs. Across the 48
angular deposit variants, median and mean A/C went from 2.680 and 2.694
to 2.589 and 2.891. In 36 equally spaced views with vertical to horizontal
ratio 0.28 the largest face averaged 51.0% of the projected area before and
35.3% after. The mean per-stone 95th percentile fell from 71.7% to 45.9%.
In the heath view the largest face now covers 47.1% of the silhouette.
This projection check fixes the measured root and tangent. Rendered ground
curves away from that plane.

The 16 other loose shapes represent mobile, abraded deposits. The last 64
serve the [shore chart](../shoreflora/coast.md). Its collision queries,
sun visibility and raster geometry share all 14 supporting planes and 36
physical edges per hull. GPU-only scatter still has no independent flight
collision. Loose ground pins assume one local tangent. Steep curvature and
overlapping blocks can leave gaps or compound contact darkness.

## Light and wear

Every face has a distinct first vertex in the shared triangle fan. Four
or six neighbour IDs fit into the spare flat word. For a wear radius R
and ridge normal angle θ the rolling sphere touches a face at distance
R (1 − cos θ) from its neighbour's plane. Blend those normals over the
corresponding width and transition to interpolated wear at small projected
sizes. Geometry, contacts and collision retain their full angular support.

Oblique mineral planes move with each loose fragment, with tighter spacing
across the short axis. Its fractured surface and grain together carry a
weathered crust. Retention falls on mobile, wet pieces, and fresh faces
can remain bare. [Jotunheimen fan measurements](https://doi.org/10.1080/04353676.2020.1762365)
include crustose colonies several decimetres across. The age and pigment
fields here are synthetic. They do not identify species or date a block.
The shore chart keeps the continuous regional bedding coordinates.

The two singular values a and b of the pixel to surface map give a cheap
estimate of the larger one via sqrt(a² + b² − ab). The estimate is exact
at equal scales and at grazing incidence, with maximum relative error
13.4%. A near-edge-on face at 7° vertical field of view showed a visible
moiré pattern with the former capped cosine footprint. Isotropic mip
selection suppresses it at some cost to detail along that edge.

[Roughton on hemispherical irradiance](https://advances.realtimerendering.com/s2024/content/Roughton/SIGGRAPH%20Advances%202024%20-%20Hemispheres%20Presentation%20Notes.pdf)
and [EON](https://jcgt.org/published/0014/01/06/paper.pdf) discuss directional
light and the energy budget of rough diffuse surfaces. We retain the
terrain's diffuse convention, apply the atmospheric sky moments to each
worn face and bound its sky opening by the tilted support. The remaining
directions receive light from the hills and a finite patch of nearby ground.
The local tangent of the worn face clips both direct diffuse and
specular energy.

The [bounce test](../shoreflora/bounce.cpp) compares the ground shadow
approximation to projected polygons. I fitted the coefficients on even variants. The fan
order yielded 1,331,328 projections and 631 independent 4,096-ray bundles.
Ray and polygon integration differed by .0006 RMS. The held-out odd
variants gave .0369 RMS and +.0002 bias for the combined shadow wedge.
A contact uses the estimated colour of its receiver for the chromatic
part of the unshadowed return. On the heath the 28 × 5 patch at (634,480)
changed from mean RGB (31,61,92) before the contact correction to
(46,65,57). Unlit stones skip solar intervals while retaining the depth
receiver test against the actual hull.

## Native pictures and motion

I used Szilas's [Geiranger rocks](https://commons.wikimedia.org/wiki/File:Geiranger_fjord_rocks_and_vegetation.jpg)
and [vertical cliff](https://commons.wikimedia.org/wiki/File:Geiranger_fjord,_face_in_the_vertical_cliffs.jpg)
at native resolution. In the first picture, fractured edges interrupt the
paler upper surfaces, with islands of darker material visible across several
scales. The second shows a worn lip over a deep recess and a more granular
skin. I compared crops of similar projected size. Sun direction, camera
response and metres per pixel differ. The measurements constrain local
contrast, without implying a surveyed match.

[Spatial bands](../uplands/bands.py) use successive Gaussian residuals
near one, two and four pixels in 8-bit luminance. The render rows are
1120 × 700 with a fixed gain in the eye path. The earlier surveys place
the stone somewhat differently. A fixed rectangle therefore samples
different exposed rock.

| Source and crop x y w h | First | Second | Third |
| --- | ---: | ---: | ---: |
| Geiranger rocks 2863 1314 140 132 | 6.10 | 9.97 | 12.40 |
| Vertical cliff 2092 3804 173 68 | 7.47 | 9.94 | 11.06 |
| Cliff recess 1428 2501 122 84 | 6.27 | 7.60 | 7.71 |
| 56196c0 and 118a3ce side 459 333 168 63 | 4.96 | 5.91 | 7.57 |
| 85bbbb4 side | 5.42 | 5.31 | 6.18 |
| Revised side | 7.45 | 8.91 | 10.89 |
| 85bbbb4 macro 431 338 254 127 | 1.78 | 2.54 | 3.32 |
| Revised macro | 6.97 | 8.78 | 11.51 |
| 85bbbb4 end 540 372 89 44 | 7.23 | 6.09 | 5.95 |
| Revised end | 7.96 | 10.18 | 12.39 |

I also viewed the same root from above and across the slope, under
sun azimuths 98°, 193.1° and 263°, and at 41°, 17° and 7° vertical
fields of view. The body turns from backlight to side light without
moving its cleavage. Some thin facets remain soft edge on. The manual
photo path used by look focuses at distance and loses more fine contrast
at close range. The study leaves the camera model unchanged.

For motion I used [William Lewis's low-level F-15E footage](https://www.dvidshub.net/video/835450/f-15e-low-level-aerials),
native frames 2618, 2622, 2626 and 2630, crop 1390 170 490 315. Rocky
terrain passes behind the aircraft. I checked how much texture remains
attached over three intervals of about 67 ms. The same [tracking
test](../uplands/bands.py) accepts forward and backward tracks within
0.65 pixel. Gain, terrain type and flight speed differ significantly.

| View | Retained tracks % | Median travel px | Warped RMS |
| --- | ---: | ---: | ---: |
| F-15E footage | 34.1 | 44.0 | 10.17 |
| 56196c0 and 118a3ce photo, heath | 97.3 | 10.4 | 2.24 |
| 85bbbb4 photo, heath | 96.7 | 9.6 | 2.13 |
| Revised photo, heath | 96.0 | 8.8 | 2.99 |
| 85bbbb4 F4, heath | 96.1 | 9.6 | 3.13 |
| Revised F4, heath | 96.3 | 8.8 | 3.33 |
| 85bbbb4 F4, shaded talus | 27.6 | 85.9 | 4.85 |
| Revised F4, shaded talus | 30.1 | 82.9 | 5.47 |

The heath crop is 420 294 270 173. Talus is 330 356 470 233. Additional
contrast raises residuals alongside comparable or better tracking in F4.
These are short lateral moves in the renderer with the glasses sensor,
without head motion or automatic exposure. The fast talus crop loses
most tracks. Its residual only describes the surviving subset.

## Checks and cost

The mesh test checks fan neighbours, support on every slope direction,
winding and clipping. All 128 variants were closed. Across 19 paired
launches the 82,192-byte library took .228 ms median and .326 ms p95
to generate. The original took .189 and .236 ms. A separate invocation
on this shared machine reached 7.23 ms. Minimum triangle area rose from .000149 to .001433 in squared diameter units.
Maximum vertex radius is .5712 diameters. One of 131,072 ray tests differed
between the 16-bit mesh and exact shadow planes. Eight rotating and
translating collision sweeps agreed within .10 mm of travel at 60 m/tick.
Both charts reported zero quota drops. The angled-light GPU test retained
219 anchors over a camera nudge and placed roots within .075 mm of the
independently evaluated terrain.

The rocks stage includes shrubs and contacts. AMD Radeon 780M timestamps
with Vulkan validation, eight warm-up and 32 measured frames, give the
following median and 95th percentile in microseconds. The comparison
uses 85bbbb4 with its own shaders and mesh, then the revised renderer.

| View | Original µs | Revised µs |
| --- | ---: | ---: |
| Heath | 148 / 153 | 140 / 144 |
| Shaded talus | 354 / 368 | 375 / 394 |
| F4 heath | 144 / 152 | 141 / 146 |
| F4 shaded talus | 357 / 372 | 378 / 392 |
| Eye shore | 720 / 760 | 760 / 799 |
| Eye wide shore | 285 / 294 | 267 / 278 |
| Olden forest | 70 / 72 | 70 / 74 |
| Olden shrubs | 303 / 316 | 298 / 319 |

In separate trials the 7° view took 801 µs with all-plane edge wear.
Passing neighbours via each fan brought that to 709 µs. The final higher
contrast version measured 722 µs in that single frame. Skipping unlit
solar intervals saved about 67 µs in the moving talus test. The near
shore was still expensive at 834 µs. Keeping continuous broad wear on
attached slabs recovered about 74 µs there. The dense talus and close
waterline retain a cost increase. Timings are device and scene specific.
There is no new GPU allocation, sampler, material asset or per-frame CPU
upload.

## Reproduction

From the repository root with a working Vulkan build, NumPy and OpenCV,
use the following commands. For a historical comparison use the same
study directory in a separate checkout with that revision's own assets,
shaders and renderer.

```sh
D=.cache/blocks
R=research/blocks
mkdir -p "$D"/{eye,photo,f4}
make -j2 -f Makefile -f "$R/study.mk" -f research/shoreflora/lab.mk \
    build/blocks build/shoreflora_mesh build/shoreflora_pages \
    build/shoreflora_chart build/shoreflora-bounce build/shoreflora build/look
build/shoreflora_mesh
build/shoreflora_pages
build/shoreflora_chart
build/shoreflora-bounce
build/blocks mesh > "$D/library.bin"
python3 "$R/profile.py" "$D/library.bin"
tools/validate build/shoreflora angles
tools/validate build/look "$D/near.png" 4385.14666 -15084.95376 954.27580 \
    76.3 17.7 0 193.1 51.4 41 1120 168 9.35 700 assets/fjord.efh
tools/validate build/blocks "$D/eye" assets/fjord.efh "$R/vision.txt" eye still
tools/validate build/blocks "$D/eye" assets/fjord.efh "$R/shore.txt" eye move
tools/validate build/blocks "$D/photo" assets/olden.efh "$R/oldflight.txt" photo move
for mode in photo f4
do
    tools/validate build/blocks "$D/$mode" assets/fjord.efh "$R/flight.txt" "$mode" move
    python3 research/uplands/bands.py 420 294 270 173 "$D/$mode"/s6-{0,8,16,24}.png
    python3 research/uplands/bands.py 330 356 470 233 "$D/$mode"/talus-{0,8,16,24}.png
done
python3 research/uplands/bands.py 459 333 168 63 "$D/eye/side.png"
```

The pose files list name, eye XYZ in survey metres, camera azimuth and
elevation, solar azimuth and elevation, vertical field of view in degrees
and rightward speed in metres per second. Gain is 9.35 and the simulation
samples 120 Hz. The shore pass moves at 16 m/s. Reference film source and
native timing are recorded in [the video study](../video/README.md).
