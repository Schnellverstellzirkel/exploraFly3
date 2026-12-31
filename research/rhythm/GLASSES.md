# Pilot motion in the Grumman reference

See [the current F4 rig](WEARABLE.md) for updated measurements, motion
analysis and replay tests. The last section below describes the earlier rig.

The [selected cockpit video](https://www.youtube.com/watch?v=SvJ_o_QdmI0)
shows a propeller aircraft over Texas, a runway approach, and a return
to flight. On-screen titles identify a Grumman Traveler and Meta glasses.
This analysis uses only its local 1280 × 720, 30 Hz H.264 visual stream.
There are 5,832 frames in 194.4 s.

**The 16∶9 framing changes during the edit.** At 102.000 s the image
moves 107.18 px upward beyond the motion on neighbouring frames. The
airframe and distant scene continue through the jump. At 118.000 s
a second 26.30 px upward jump coincides with a title. These are strong
evidence of vertical reframing. Ray-Ban documents
[portrait capture and adjustable stabilization](https://www.ray-ban.com/usa/discover-ray-ban-meta-ai-glasses/clp%20)
and [Meta lists several capture modes](https://www.meta.com/ai-glasses/ray-ban-meta-gen-2/).
A crop from an upright picture is plausible. This copy does not establish
the exact capture mode, hardware generation, original vertical field,
or a single principal point shared by all shots.

**The image shows stabilization consistent with a pilot trying to hold
the distant scene steady.** During approach, above 1 Hz the vertical
motion of the skyline measured 0.65 px RMS while two cabin fasteners
moved 2.36 px RMS. Later these numbers were 0.76 and 4.80 px. At higher
frequencies the tracks move together more closely. The stream supplies
no gyroscope data, camera settings or unstabilized companion. Voluntary
movement, passive neck dynamics, translation at finite depth, electronic
stabilization and editing all remain possible contributors. The video
alone cannot identify an electronic stabilization gain or prove where
in the pipeline smoothing happened.

## Removing edits from the motion estimate

[glasses.py](glasses.py) reads only the native luma plane. It measures
frame differences on a seven-pixel grid. It also tracks up to 420 corner
features per pair with [pyramidal Lucas–Kanade flow](https://docs.opencv.org/4.12.0/dc/d6b/group__video__track.html),
using half-resolution search coordinates, 17 × 17 windows and four
levels. It excludes title regions and points within 14 native pixels
of an edge. Tracks must pass a reverse check within one native pixel
and a patch error gate in both directions. All displacements reported
here use native pixels. No imagery is stored or rendered by the test.

[glasses_stats.py](glasses_stats.py) estimates translation at the
picture centre, rotation and uniform scale with a
[robust similarity fit](https://docs.opencv.org/4.12.0/d9/d0c/group__calib3d.html).
Only 4,145 of the three-transition windows pass the consistency check
of at least 20 surviving tracks per step and more than 60% inliers
within 2 px on all three steps. Subtracting the mean adjacent
translation from the middle transition isolates short abrupt shifts.

| Transition into frame | Time (s) | Tracked / candidate | Δx excess (px) | Δy excess (px) | Fitted scale | Fitted rotation |
|---|---:|---:|---:|---:|---:|---:|
| 3060 | 102 | 208 / 327 | +0.02 | −107.18 | 1.0024 | +0.133° |
| 3540 | 118 | 93 / 241 | −0.62 | −26.30 | 1.0055 | −0.142° |

Frame 3060 itself has a −104.84 px vertical shift, bracketed by
+2.25 and +2.42 px. After omitting these two events and their immediate
neighbours, the largest remaining absolute vertical residual among
the accepted windows is 3.88 px.

I also inspected frames on both sides of the prominent cuts at
8, 20, 27, 39, 62, 74, 94 and 178 s. Their mean absolute interframe
luma changes range from 37.76 to 73.01 code values. Seven yield no
accepted tracks. The 39 s change retains 11 of 174 points and jumps
in both axes. I excluded all eight and the opening and closing fades
from the stabilization estimates. High scene change also occurs during
genuine glances. Between 51 and 61 s the median speed of tracked
features reaches 659 px/s, with a 95th percentile of 2,548 px/s, using
frames with at least 20 retained tracks. In the 8–17 s instrument shot
the corresponding values are 21.9 and 32.4 px/s. These are apparent
scene velocities, including parallax, aircraft motion and the rotating
propeller. They give no unique neck angular velocity.

## Cockpit and landscape tracks

[glasses_panel.py](glasses_panel.py) tracks fixed dashboard details
using 33 × 33 luma templates with a ±9 px per-step search,
[normalized cross-correlation](https://docs.opencv.org/4.12.0/df/dfb/group__imgproc__object.html)
and parabolic subpixel interpolation. Seven of ten features remain
above a correlation of 0.80 throughout 8–17 s. Their common displacement
spans 152.72 × 17.09 px. Its RMS above 1 Hz is 0.577 × 0.256 px and
above 5 Hz is 0.065 × 0.060 px. Individual feature scatter above
5 Hz is 0.095 × 0.100 px, so the common high-frequency component
is near the measurement floor.

[glasses_track.py](glasses_track.py) treats the windshield and landscape
independently over 930 frames from 118 to 149 s.

* For the windshield, a single 25 × 25 screw template from 124.000 s
  searches the upper bow. Two or three peaks must pass 0.70
  correlation and bounds on spacing and curvature. There are 807
  candidate pairs, including 545 triples. The two uninterrupted
  intervals below have 414 and 348 frames with correlation minima
  of 0.826 and 0.797. They end before the hardware leaves the crop.
  The midpoint measures displacement. The angle of the line joining
  the two screws is a local image angle and includes projection changes.
* For the distant skyline, 92 eight-pixel strips vote for a downward
  brightness step. The strongest line is refined with four robust
  least-squares passes. Between 62 and 92 strips contribute per frame,
  with median 88. The median spatial residual is 1.50 px. Repeating
  the fit on disjoint alternating groups of three strips gives median
  absolute differences of 0.187 px in height at x = 640 and 0.041°
  in angle. The 95th percentiles are 0.684 px and 0.179°. These check
  spatial consistency. Terrain profile and shared sky-edge bias can
  affect both fits.

Each complete interval is filtered independently in both directions
with a third-order Butterworth high-pass. The first and last 15 frames
are discarded. The source Nyquist frequency is 15 Hz. Frequencies
refer to the delivered video, which can alias faster vibration.

| Time (s) | Cutoff (Hz) | Screw x RMS (px) | Screw y RMS (px) | Screw angle RMS | Skyline y RMS (px) | Skyline angle RMS | Vertical correlation |
|---|---:|---:|---:|---:|---:|---:|---:|
| 118–131.8 | 1 | 4.575 | 2.359 | 0.114° | 0.653 | 0.030° | 0.285 |
| 118–131.8 | 2 | 1.140 | 1.189 | 0.063° | 0.567 | 0.018° | 0.442 |
| 118–131.8 | 5 | 0.234 | 0.379 | 0.049° | 0.325 | 0.014° | 0.806 |
| 137.4–149 | 1 | 5.655 | 4.804 | 0.130° | 0.755 | 0.040° | 0.211 |
| 137.4–149 | 2 | 1.495 | 1.375 | 0.082° | 0.692 | 0.034° | 0.569 |
| 137.4–149 | 5 | 0.303 | 0.508 | 0.061° | 0.417 | 0.024° | 0.736 |

The first interval's skyline angle spans 14.23° even though rapid
variations are small. A forced level horizon would discard this
important banking cue.

## Head dynamics

A seated pilot can actively oppose body rotation while looking around.
[Happee, Kotian and de Winkel](https://www.frontiersin.org/journals/neurology/articles/10.3389/fneur.2023.1266345/full)
report the importance of rotational rate and orientation feedback for
human neck stabilization. The
[2025 lateral perturbation study](https://arxiv.org/abs/2508.00928)
examines task-dependent postural control. These studies motivate the
choice of dynamic variables. The parameters below are game design
choices. Both the aircraft and its pilot differ from the measurements
in those studies.

[Eyewear geometry](../../engine/eyewear.hpp) places the lens at the
corner of the glasses and moves it about the head pivot with user input,
following the principle of [viewpoint translation during head rotation](https://msl.cs.uiuc.edu/vr/node286.html).
[Journey](../../engine/journey.cpp) then asks [RigStabilizer](../../engine/rhythm.hpp)
to apply a physical secondary turn about the same pivot, followed by
a purely optical orientation correction. User pan and tilt remain
immediate. The pilot looks freely through turns. This is the baseline
rig. F4 adds the optional motion described below.

For body rate ω, existing filter variables lag and angle, and time
constants A = 0.32 s and B = 0.024 s, the rate after both poles is

```text
v   = ω + lag + angle / A
v'  = −angle / (A B)
u   = −T v
ρ²  = |u|² + T⁴ |v'|²
head rotation vector = u / sqrt(1 + ρ² / L²)
```

The response interval T is 0.24 s. The limit L is 1.5°. Together
the two terms bound the response when either the smoothed rate is
large or it is about to reverse. Limiting only the current speed
introduced a strong third harmonic during alternating turns. The
derivative is available analytically from the existing filter state.
Both head position and orientation are recomputed from the current
pose at every sample. The actual eye-to-pivot distance is preserved.
The separate 0.45° electronic correction leaves lens position unchanged.
## F4 in flight

See [pilot glances](GLANCES.md) for measurements and the flight replay.
The mouse and stick aim a target. [HeadMotion](../../engine/head.hpp)
runs at 240 Hz and takes a fractional prediction on a copy. For angular
error *e* and velocity *v*, reach in degrees is the length of the vector
(*e*, 0.18 s × *v*). Pan and tilt share the angular frequency
3 + 1/(0.012 + 0.007 × reach) in rad/s for a critically damped step.
The momentum term keeps bandwidth continuous in a reversal. At 41°, 73°
and 96° the measured 10–90% times for instantaneous targets are 0.412,
0.538 and 0.600 s. A quarter degree adjustment takes 54 ms.

The shoulder follows with a separate time constant. Compute specific force
at the seat from the linear change in velocity, gravity, tangential and
centripetal acceleration. Limit the response independently per axis to
accommodate the fictional drive. Gaze speed couples to head roll and pitch,
and projecting earth-up on the current horizontal right axis provides a
partial counter-bank. A panel check moves the lens forward. The physical
lens follows this displacement before the residual shaft vibration.
Magnification reduces off-target motion. The exterior views use the
angular pursuit and reduced shake without the pilot's seat dynamics.

For a stationary pilot test at the reference focal length, take the same
hardware landmark as `glasses_flight.cpp` 60 cm ahead. Use a level aircraft
at 180 m clearance, unit load, power 0.75, 965 rpm and 90 seconds at 30 Hz.
The same 1 Hz high-pass as above gives 3.70 × 2.76 px RMS for the landmark
and 0.50 px vertical RMS at infinity. At 2 Hz the corresponding values are
1.54 × 1.36 px and 0.38 px. The simulated peak lens displacement was 12.9 mm.
This test isolates the effect added by F4. The source aircraft was moving
and the distance to its fasteners is unknown. The game uses a wider default
field, so the movements occupy fewer pixels at the same display width.
