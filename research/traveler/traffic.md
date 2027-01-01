# Kerrville through traffic

The right-hand highway has three distinct moving highlights. An outbound
one passes a first oncoming vehicle near the entrance. A second oncoming
one appears farther down the road. A separate stationary point near the
entrance belongs to the site survey. Only the observations use footage.

## Route and support

[SparScene](https://arxiv.org/abs/2512.21133) uses lane topology to
constrain traffic motion. [SUMO](https://sumo.dlr.de/daily/userdoc/Simulation/VehicleSpeed.html)
distinguishes an unobstructed speed from the effects of other vehicles.
This tile has one through S1200 and sparse traffic. Use the existing
four-lane paint spacing and a constant free speed per lane. Smooth the
survey chords and lane widths together over about 17 m RMS to avoid
steering impulses. The four resulting Hermite paths are 4192–4198 m
long. A 360 m off-map interval allows the fleet to rotate at the boundary.
Six slots per lane give irregular headways and about 130–140 vehicles per
hour per lane. The headways and vehicle mix are assumptions. There are no
turns, queues, lane changes or collision responses.

At native 1920×1080, project the surveyed centreline and neighbouring
lanes through the [camera track](README.md). Find connected highlights
within 14 pixels of the road, above 174 luma and at least 25 above a
7-pixel Gaussian surround. Fit initial station and signed speed with
Cauchy loss against centroid coordinates. Use the rendered vehicle
centroids to refine for the offset of the illuminated panels from the
axles. The three seeds are 1173 m at +28.1 m/s, 1719 m at −28.8 m/s and
2121 m at −27.7 m/s from the low-Y end of their lanes. The angular
size and intensity favour tall light-coloured bodies over sedans. The
exact vehicle types and lane assignments are uncertain.

Four wheel heights on the collision triangles and suspended slab determine
body pitch, roll, heave and diagonal spring displacement. The body shapes
are generic. The [fleet guide](https://content.fordpro.com/content/dam/fordpro/us/en-us/pdf/fleet-vehicles/fleet-solutions/2025_FordPro_Solutions_Guide.pdf#page=45)
provides a scale check for the wheelbases and roof heights. For road paint
and auto clear coat the engine shares the dielectric GGX response. The
sky reflection follows the layered lighting approach of
[Kneiphof and Klein](https://cg.cs.uni-bonn.de/publications/kneiphof-2022-real)
with one smooth coat and no flake model. A [bounded projection](https://dev.epicgames.com/documentation/unreal-engine/decal-materials-in-unreal-engine)
uses the winning depth, two sun-swept solids and local tyre contact
occlusion. This approximates the silhouette and preserves the air between
the camera and receiver. Moving vehicles receive the static field shadows
and only cast onto surfaces near the road plane.

## Independent motion check

Fit on every sixth exposure and compare silhouettes on the intervening
third exposures of the 30 Hz approach. Reserve frames 211, 214, …, 529.
Capture both runs continuously at native resolution after 12 warm-up
exposures. Omit merged highlights and any match where one detection
could fit two vehicles or one vehicle has multiple candidate highlights.
In ellipses of radii 10 and 7 pixels around 188 detections, mean absolute RGB
errors against the pilot recording were as follows.

| Vehicle | Detections | Empty route | Traffic | Pilot peak Y′ | Traffic peak Y′ |
|---|---:|---:|---:|---:|---:|
| Outbound | 96 | 26.79 | 25.20 | 238.65 | 231.73 |
| First inbound | 45 | 27.20 | 21.97 | 245.88 | 239.63 |
| Second inbound | 47 | 16.12 | 14.84 | 232.01 | 222.27 |

Across all detections the error fell from 24.22 to 21.83. Weight the
centroid by luma above the surrounding median plus eight codes. The
median miss was 2.42 pixels. For 176 successive pairs 0.1 s apart the
displacement error was 0.81 pixels at the median and 1.78 at P90.
The effect is local. Across the whole fixed 920×300 region from
(1000, 405) the error rose from 8.991 to 9.000. The largest extra errors
were on darkened pixels, including shadows and other vehicles. A separate
run including the rough asphalt, low air and grass changes gave 22.36 to
20.91 in the ellipses and 7.850 to 7.860 across the wider region.

The moving edges are still displaced from the observed ones. With
the updated light and vegetation, the mean absolute error of frame-to-frame
RGB changes at 30 Hz rose from 2.929 to 2.948 across that region
(frames 210–530), and from 13.67 to 16.08 in the reserved ellipses.
Camera registration, unresolved traffic, and simplified body and shadow
shapes limit pixel agreement.

## Checks

Build with `make -f Makefile -f research/traveler/lab.mk build/survey-traffic build/traveler-probe build/traveler-timing`.
`build/survey-traffic` samples the four lane leaders at 20 Hz and checks
the whole stream at 1 Hz, including a one-day seek. Of 33,426 poses, the
largest speed error was 0.021 m/s, horizontal acceleration 1.98 m/s² and
wheel support error 0.037 mm against the model. The smallest same-lane
spacing exceeded 530 m. The bridge check at 34 s puts the vehicle
7.08 m above the underlying terrain.

For a free camera on the bridge use
`build/traveler-probe bridge.png 34 8 1280 0 1 55.4 -377.5 9.6 58.7 -20.4 34`.
The 13-sample native probe at 10 s matched the game capture byte for byte.
On the Radeon 780M with Vulkan validation disabled for timing, alternating
180-frame runs from frame 210 gave GPU medians of 4.796, 4.860, 4.775 and
4.796 ms with traffic off, on, on and off. Vehicle and contact timestamps
summed to 0.009 ms per frame. A separate 10,000-frame CPU run took
0.018 ms per frame to sample all slots.
