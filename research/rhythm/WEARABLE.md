# F4 cockpit movement

In the [Grumman Traveler approach](https://youtu.be/SvJ_o_QdmI0?t=118) the
nearby windshield bow shifts while the distant skyline barely quivers.
During the [instrument hold](https://youtu.be/SvJ_o_QdmI0?t=8) even nearby
markings stay remarkably still. One global rotation cannot reproduce both.
I inspected the bow, gauges and [crossing glances](https://youtu.be/SvJ_o_QdmI0?t=59)
in sequential crops, then remeasured 930 approach frames and 270 panel
frames from the local 1280 × 720, 30 Hz stream. See [tracking and edits](GLASSES.md)
and [glance timing](GLANCES.md). The reference has no IMU, eye tracking,
raw companion or known fastener depth. The following is one plausible
model calibrated to the visible motion.

## From seat to sensor

* In `118a3ce` the solver subtracted propeller and buffet offsets from the
  previous spring position, integrated, then added new offsets. A freshly
  centred spring never had the first offset. This could cause a false
  initial transient and made the exact state depend on shaking even with
  F4 off. [HeadMotion](../../engine/head.hpp) again integrates only gaze,
  specific force at the seat, bank and shoulder response at 240 Hz.
* [Moore et al. (2026)](https://doi.org/10.1016/j.ergon.2026.103928)
  measured how seat vibration reaches the head across four postures and
  two back supports. Their rotorcraft study discusses the seated body's
  4–6 Hz mode. [The glasses model](../../engine/wearable.hpp) uses a
  5.2 Hz damped oscillator (ζ = 0.46) evaluated analytically at four and
  eight times shaft speed. At 965 rpm the upper order is 129 Hz, above
  the physics Nyquist limit. A phase evaluation at the requested instant
  keeps it out of the integrator. Small residuals can alias on display.
* Cubic spline derivatives supply irregular sway, heave and faster angular
  excitation. Dynamic pressure, load, stall margin, separation and boost
  drive the response. A varying 0.28 Hz breath moves the chest forward
  and up with a small opposing nod. [Experiments on seated
  respiration](https://pubmed.ncbi.nlm.nih.gov/8061303/) motivate this
  coupling. Frequencies, damping and amplitudes here are design choices.
* Shoulder velocity predicts a small neck deflection over 26 ms. For a
  downward look toward chart height, bracing reduces sway and the pilot
  counter-rotates against translation at roughly arm's length. This infers
  a nearby target from direction alone. The visible pilot and spectacle
  lens use one seated pose. The aircraft can bank freely.
* [SensorFlow (WACV 2025)](https://jiyangyu.github.io/sensorflow/) uses
  angular motion for frame-rate-independent pre-stabilization. The engine
  knows the pose and excitation directly. It resamples just the involuntary
  angular component at 25 ms intervals over the preceding 100 ms using a
  five-tap binomial filter at the current load. This and the existing
  aircraft correction share a 0.45° limit about the lens. Neither the
  physical lens position nor voluntary aim goes through the filter.
  No image warp, history buffer or extra GPU pass is needed.

## Motion measurements

The harness samples 30 seconds of neutral route 1 after two seconds to
settle, projecting a fixed mark 60 cm ahead and the ideal horizon at
the [reference scale](../video/glasses.md) of 1,050 px focal length. The
instrument fixture uses a level aircraft and a 25° downward look. Values
are RMS above 1 Hz at 30 Hz, third-order Butterworth applied forward and
backward with 15 frames trimmed at each end. All units are pixels except
roll. The two measured windows exclude head checks.

| View | Bow x / y | Skyline y | Roll ° | Panel x / y |
|---|---:|---:|---:|---:|
| Traveler 118–131.8 s | 4.58 / 2.36 | 0.653 | 0.030 | |
| Traveler 137.4–149 s | 5.66 / 4.80 | 0.755 | 0.040 | |
| Traveler 8–17 s | | | | 0.577 / 0.256 |
| `56196c0` | 3.47 / 2.71 | 0.482 | 0.016 | 3.746 / 2.332 |
| `118a3ce` | 3.47 / 2.71 | 0.486 | 0.016 | 3.747 / 2.334 |
| F4 update | 5.05 / 3.74 | 0.694 | 0.030 | 0.501 / 0.305 |

At the game's 124° wide stop, normalized to the same scale, bow motion
above 1 Hz changed only slightly (5.06 / 3.96 to 5.05 / 3.74). Above
2 Hz it fell from 2.14 / 1.95 to 1.42 / 1.42, closer to the Traveler's
1.14 / 1.19 and 1.50 / 1.38. The skyline above 5 Hz is still slightly
quiet (0.313 vs 0.325 and 0.417). In a fixed 3.5 g, 152 m/s, 12° angle
of attack, 14% separation test, bow y above 5 Hz was 0.41, 1.76 and
0.77 px respectively. There is no matching high-load reference.

### Actual 1080p output

I also compared the route 1 cockpit captures and decoded three matching
30 Hz films per revision. For each hold, integrate median pyramidal
Lucas–Kanade flow over a 300 × 252 instrument crop. Use forward/backward
error below one pixel and patch errors below 16. The films use the
default wide lens. These native pixels differ from the calibration above.

| Version | Looking ahead, panel x / y above 2 Hz | Looking down, panel x / y above 2 Hz | Fast wing check peak °/s |
|---|---:|---:|---:|
| `56196c0` | 0.692 / 0.548 | 0.915 / 0.834 | 287.9 |
| `118a3ce` | 0.695 / 0.551 | 0.916 / 0.829 | 270.8 |
| F4 update | 0.398 / 0.265 | 0.252 / 0.098 | 264.3 |

The wing check uses a full-frame bearing fit over 43 pairs. A rapid
mouse sweep in a bank mixes parallax and aircraft rotation. It remains
faster than the measured 70–153°/s glances with unknown input. In the
[controlled crossings](pursuit.py), pitch follows yaw by 105, 112 and
120 ms versus 115, 128 and 100 ms in the footage. Image roll remains
less convincing (−25.7° vs −10.4° on the first crossing and opposite sign
on the second). For a 1° step, a bounded 22 ms upper-neck lead reduces the
time to half the voluntary angle from 86.5 to 64.9 ms with 0.022° overshoot.
The same lead applies to an extra mouse look over recorded glasses motion.

## Cost and replay

On a shared Ryzen 7 7840HS, median of three runs of 7,200 wide route ticks
including `Journey::sample` gave 3.82 / 4.94 µs (p50 / p95) for `56196c0`,
4.06 / 4.96 µs for `118a3ce` and 4.16 / 5.14 µs here. Scheduling and clock
variation exceed the last difference. These timings exclude rendering.

The clean rig's 36,000 projected samples matched `56196c0` to printed
precision. Eleven recordings across all three builds passed checkpoint
verification and 26,880 reverse half-tick comparisons. The short-lived
vibrating EFT3 variant had no version flag. On load, [the reader](../../engine/trace.cpp)
checks one eligible cockpit interval and retries a pose mismatch with
the old arithmetic, still requiring exact agreement. Files too short
to contain a distinguishing checkpoint use the clean interpretation.
Playback uses today's camera model. Sequential and indexed reads now
also agree on exterior checkpoints with no motor record.

## Repeat

Use the same [harness](wearable.cpp) and lab target on each revision.
The [analysis](wearable.py) takes one or more output tables. With the
local silent reference available, run
`python3 research/rhythm/glasses_track.py 118 149` and
`python3 research/rhythm/glasses_panel.py`, then add `--reference .cache/rhythm/meta` to the last command.

```sh
make -f Makefile -f research/trace/lab.mk build/fly build/wearable build/pilot-glances
build/wearable > /tmp/rig.txt
build/wearable --panel /tmp/panel.eft
build/pilot-glances /tmp/pilot.eft
build/wearable /tmp/panel.eft /tmp/pilot.eft
film() {
    build/fly --single --route 1 --mount cockpit --mute --fps 30 --size 1920x1080 "$@"
}
film --glasses --start 4 --seconds 2.4 --film /tmp/ahead.mp4
film --replay /tmp/panel.eft --start 0 --seconds 3 --film /tmp/panel.mp4
film --replay /tmp/pilot.eft --start .55 --seconds 1.45 --film /tmp/scan.mp4
python3 research/rhythm/wearable.py /tmp/rig.txt --hold /tmp/ahead.mp4 \
    --panel /tmp/panel.mp4 --scan /tmp/scan.mp4
```
