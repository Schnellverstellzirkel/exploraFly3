# Pilot glances

These measurements distinguish looking around from the smaller residual
motion in [steady flight](GLASSES.md). They describe projected image motion.
The head, aircraft, optical stabilization and edit all contribute.

## Grumman and glasses

In the [Grumman flight](https://youtu.be/SvJ_o_QdmI0?t=51), the pilot
looks between the side window and the cowl, then down into the panel.
For every pair of frames, fit one rotation to the matched unit bearings.
Use five reweighted proper orthogonal Procrustes fits with a Cauchy
weight on the chord error, scale max(2 px, median error) at the
[measured focal length](../video/glasses.md) of 1,050 px.
The yaw and pitch columns sum the two local angular increments. Arc
sums their Euclidean lengths. Speed is the norm after smoothing the two
components (Gaussian σ = 0.75 frame). The interval is the time between
crossing 10% and 90% of the arc, linearly interpolated. The last column
is the median per-frame median chord error in focal-plane pixels.

| Window (s) | Yaw | Pitch | Roll | Arc | Peak °/s | 10–90% (s) | Error |
|---|---:|---:|---:|---:|---:|---:|---:|
| 41.43–42.66 | −41 | 1 | −1 | 41 | 70 | .646 | .61 |
| 51.62–52.61 | 41 | 1 | −10 | 41 | 96 | .450 | .74 |
| 53.60–54.50 | −72 | 10 | 13 | 74 | 153 | .495 | 1.36 |
| 59.22–60.40 | 85 | −41 | −10 | 96 | 153 | .601 | 2.02 |
| 68.73–69.57 | 48 | 0 | 14 | 48 | 116 | .426 | 1.14 |
| 70.77–71.72 | 44 | −22 | 6 | 50 | 81 | .569 | 1.64 |
| 72.60–73.81 | 36 | −19 | −5 | 44 | 86 | .596 | .59 |

Angles are in degrees. The roll column gives rotation of the image
(clockwise positive). The same horizontal direction can accompany either
sign of roll. Changes in aircraft bank and parallax preclude deriving
a fixed head roll from this column. The cut at 74 s is excluded.

## Warbirds

The [Tri-State Warbird Museum Mustang](https://youtu.be/RQCBihrk0EY?t=695)
offers quick wing checks in a bank. Its lens projection is unknown.
Instead of inferring angles, take the median horizontal motion over
tracks within 148 px of the centre at 480 × 360. Use native 30 Hz
luma and reject tracks with more than 1 px forward-backward error or
18 levels of patch error. At least 36 tracks survived per pair over
694–708 s. Time the absolute horizontal path within each selected window.

| Window (s) | Net frame widths | Peak widths/s | 10–90% (s) |
|---|---:|---:|---:|
| 695.10–695.96 | +.600 | 1.86 | .362 |
| 695.96–696.60 | −.462 | 1.67 | .354 |
| 700–701.15 | +.925 | 2.03 | .434 |
| 703.78–704.50 | −.500 | 1.14 | .427 |
| 704.51–705.10 | +1.065 | 4.10 | .273 |

These are hand-selected examples. Changing window endpoints changes
the measurements, especially during the last rapid reversal.
[Warbird formation flying](https://youtu.be/M9FY0GMhhHk?t=814)
shows a long hold off the wing. A camera facing the pilot in
[a civilian mock dogfight](https://youtu.be/zLqrlcw3DSk?t=559)
shows a substantial sustained side and upward look even as the bank
changes. Both are edited. The [K8 glider](https://youtu.be/loOehgr1i0Y?t=190)
gives an example of a relatively steady panel during a turn. These are
qualitative checks. The dogfight camera does not measure a glasses view.

## Reproduce

Run from the root with NumPy, SciPy, OpenCV, FFmpeg and local silent
copies. The script uses the existing Grumman flow cache. On an empty
cache generate the first three chunks using the procedure below.
The optional second source is the native 480 × 360 Mustang clip.

```sh
for i in 0 960 1920
do
    python3 research/rhythm/glasses.py "$i" "$((i+960))"
done
python3 research/rhythm/glances.py /path/to/mustang.mp4
```

[Head movement and its relation to hearing](https://pmc.ncbi.nlm.nih.gov/articles/PMC10338176/)
reviews the task dependence of voluntary turns.
[Head-EyeK](https://ludwigsidenmark.com/src/documents/Head-EyeK.pdf)
discusses separate gaze and head trajectories. A glasses camera rides
on the latter. The timing ranges here constrain large looks, with faster
response reserved for small player corrections.

## Rapid reversals and shoulder checks

The [pilot-facing exercise at 566 s](https://youtu.be/zLqrlcw3DSk?t=566)
separates turning the face from moving in the straps. The chin starts
high, comes down and crosses the centre of the face between 566.10 and
566.40 s. An earcup then stays in profile while the torso continues
to move. [shoulder.py](shoulder.py) follows the buckle and controls
at the right edge of the cockpit. On the silent 640 × 360 copy, 17 and
34 points respectively survived bidirectional tracking every frame
from 566.099 to 567.467 s. The median static landmark excursion was
at most 2.26 px. Subtracting that motion gives a −52.69 px horizontal
buckle displacement with first 10–90% crossings 0.701 s apart.
The movement includes a second push after 566.8 s. These are projected
distances and timings from a single maneuver. Inferring neck angles
from them alone would require more information.

```sh
python3 research/rhythm/shoulder.py /path/to/silent-360p.mp4
```

[Anthony Oshinuga's aerobatic flight](https://youtu.be/F47RnAjDi-M?t=131)
also shows why measuring whole-frame roll can be misleading. The
airframe rotates in the image. Use the canopy bow as a local reference.
[Fast-jet head checks](https://researchsystem.canberra.edu.au/ws/portalfiles/portal/62485050/The_effect_of_helmet_mass_and_aircraft_acceleration_on_cervical_spine_loads_during_typical_fast_jet_aircraft_pilot_head_motions.pdf)
motivate separate rearward and upward checks, with the pilot bracing under
acceleration. [Dynamic biplanar imaging](https://pubmed.ncbi.nlm.nih.gov/34038861/)
shows that upper and lower neck rotations include opposing bends. The
net head rotation does not determine the path of the skull base.

[HeadMotion](../../engine/head.hpp) replans a minimum squared jerk
quintic from current position, speed and acceleration to rest on every
240 Hz tick. The two axes share effort. Coupling vanishes with the
remaining error on the shorter axis. This lets a short vertical check
settle as a wide horizontal sweep continues. Input reversals carry
both derivatives across the change. The trajectory is causal and
requires no prediction of later mouse commands.

The horizon needs special care. For error *e* and horizon *T*, the
initial jerk from rest is 60 *e* / *T*³. An early fit to step times
made *T* grow too fast. Alternating equal left and right goals at each
tick amplified the slight asymmetry from the first tick until the head
turned all the way to one side. Making *T*³ affine in reach gives
monotone, saturating drive. The controller also shortens the effective
reach with speed when moving toward the goal. The same 4,800-tick
stress case now stays inside 3°. See [tests/head.cpp](../../tests/head.cpp).
The reference timings include actual pilots choosing how fast to turn.
A step in the game requests the quick end of that range. A slow sweep
follows the mouse. The constants are game design choices.

| Input step | Earlier 10–90% | Replanned 10–90% | Peak voluntary rate |
|---|---:|---:|---:|
| 41° | .412 s | .179 s | 242°/s |
| 73° | .538 s | .258 s | 305°/s |
| 96° | .600 s | .317 s | 336°/s |

The external camera can still cross the rear seam. Cockpit commands
stop independently in both directions. The pilot crosses forward to
check the other shoulder. F4 switches optics in place during the turn.
[Replay checkpoints](../trace/README.md#head-motion-in-f4) capture the
extra state, including the shoulder rotation and angular accelerations.

## Repeatable in-game flight

[pilot.cpp](pilot.cpp) applies integer relative mouse counts, recenter
events and stick inputs to the normal flight code. It writes the actual
flight to a replay and reports lens position in aircraft axes. A second
file uses the same inputs with the clean camera. The driven trajectory
contains no captured camera poses from the references.

```sh
make -f Makefile -f research/trace/lab.mk build/pilot-glances build/fly
build/pilot-glances /tmp/glasses.eft
build/pilot-glances /tmp/clean.eft clean
for mode in glasses clean
do
    build/fly --single --route 1 --replay /tmp/$mode.eft --size 1600x900 \
        --fps 30 --seconds 14 --film /tmp/$mode.mp4
done
```

Compare the port wing check at 1–2 s, instrument glance near 3.5 s,
sustained bank from 5 to 8 s and reversals at 10–12 s. The same angles
occupy fewer pixels in the game at its default 124° horizontal field
than in the cropped glasses video. [GLASSES.md](GLASSES.md) details
the projection, motion and steady-flight comparison.

## One pilot in all passes

The camera, binaural listener, reflected head, pilot silhouette in the
shadow map, shoulder harness and hand grips use one predicted pose.
[seated.hpp](../../engine/seated.hpp) carries the skull on a bent
lower neck above a moving thorax. The lower bend can translate the
head even if the upper bend cancels its roll. A moving shoulder
changes the anchor of the arm solve. The shader translates into
that frame, solves the original two lengths, and moves back into
the cockpit frame to preserve hand contact with each lever. The
airframe keeps a single immutable vertex stream. Five vec4 slots
fit in the existing 1 KiB scene stride. No allocation, dynamic
vertex upload or extra draw is needed for animation.

The game permits an unusually deep look to keep the tail in reach
with the 124° wide lens. Thoracic yaw reaches 42°, with a smaller
clavicle excursion in the straps. The relative neck reaches 78°
before transient inertial correction. Elevation is reduced under
twist and the occiput is constrained against the head pad. These
are deliberate game limits. They are estimates for this cockpit
and make no prediction about individual pilots.

The seated sweep in [eyewear.cpp](../../tests/eyewear.cpp) covers
14,400 samples under three loads and reversals at three elevations.
The largest yaw in this sweep was
119.54° and minimum lens clearance to the rear pad plane was 49 mm.
The mirror close-up in [pilot-shot](../../tests/pilot-shot.cpp)
aims the test sensor back at the glass while keeping the lens at
its physical point. In play the mirror leaves the field during a
full shoulder check.

## Following a mouse drag with the spectacles on

[Head-free pursuit](https://pubmed.ncbi.nlm.nih.gov/26979437/) depends
on where the target is as well as how fast it moves. [Head and eye
motions during fixation](https://pubmed.ncbi.nlm.nih.gov/25232108/) can
partially cancel on the retina. The physical camera travels with the head.
This motivates using the mouse to move a point of regard, then solving the
neck motion on the physics clock. The following numbers are fitted design
choices. They do not measure a specific person's reflexes.

A finite time horizon for the smallest corrections keeps a single count
from immediately stopping. Its 10–90% time goes from 21 to 100 ms. Keep
the joint's present acceleration and velocity when replanning. Include
the kinetic excursion over 190 ms in each axis. A level pan now produces
very little chin drop. During a crossing look both muscles are already
active. Extend the elevation horizon in proportion to the bounded yaw
excursion times the fraction of activity in elevation. Sharing kinetic
effort in either direction keeps the restoring drive symmetric. An
earlier prototype that delayed only downward commands drifted by 71°
under alternating left-down, right-up commands every tick. With the new
coupling the largest pan excursion was 1.26° in that test. The voluntary
motion left 200 ms after a steady 410-count sweep over 400 ms is 0.77°.

Record the motor law in bit 35 of the sensor word. It stays fixed even
when playback overrides the optics. Earlier files use the previous
response. There are no extra state variables for an arbitrary seek.

### Check against the Grumman

Use the same flow cache as above. The simulated pilot sweeps through
rounded, uniformly spaced mouse counts for half a second on a stationary
airframe, starting at an estimated window bearing. Resolve the delivered
lens motion in its instantaneous axes. Keep the span between first and
last 7% of peak speed at a 25 ms Gaussian scale. Integrate the *unfiltered*
increments in degrees. Lag is the time between crossing half of net
horizontal and vertical travel. Positive values mean horizontal first.
Bend is the range of motion perpendicular to the net path.

| Video start | Measured lag | Direct lag | Worn lag | Bend video / direct / worn | Image roll video / direct / worn |
|---|---:|---:|---:|---|---|
| 59.22 s | 115 ms | −73 ms | 105 ms | 7.4 / 5.6 / 6.5 | −10.4 / −42.2 / −26.4 |
| 70.77 s | 128 ms | −73 ms | 108 ms | 4.4 / 2.9 / 4.2 | 6.2 / −13.7 / −8.4 |
| 72.60 s | 100 ms | −63 ms | 109 ms | 3.9 / 2.1 / 3.6 | −5.4 / −14.1 / −10.5 |

These are three calibration examples. The video gives neither an input
trace nor the aircraft's motion. Roll still differs substantially,
including the wrong sign on the second glance.

```sh
make -f Makefile -f research/rhythm/lab.mk build/pursuit
python3 research/rhythm/pursuit.py --flow .cache/rhythm/meta
```
Omit the flow argument to run the engine measurements alone.
