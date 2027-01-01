# Carrying the Traveler camera through takeover

The [Kerrville landing](https://youtu.be/SvJ_o_QdmI0?t=118) at 118–149 s
provides 930 observations of the [eye relative to the cabin](rig.md).
At 240 Hz the interpolated median relative to the [body](trajectory.md) is
(−288, −235, 651) mm right, forward and up, with 0.61° pitch, −0.06° bank and
3.17° right yaw. Both historical baselines (56196c0 and 118a3ce) replayed
the approach. The live handoff can now be checked against the following
recorded exposure before the flight paths diverge.

## Model

* Recover the instantaneous mount from the cabin and eye, then subtract
  the inherited body translation and rotation from the observed eye
  velocity. Include both the body-to-camera and neck-to-lens lever arms.
  Ease back into active gaze over 0.25–1.25 s. The last seven simulation
  ticks hold the recorded pose. Use a backwards difference from the last
  moving sample for the tangent while retaining the current shaft phase.
* Keep the projection, [scan slopes](rotor.md) and crank speed at the
  cut. Store scan time per image dimension so subsequent sweep scales
  with RPM. The fitted vertical component correlates with head bank
  (r ≈ 0.80), so the scan direction follows a filtered fraction of it.
* [Pilot head tracking](https://pubmed.ncbi.nlm.nih.gov/17571658/) supports
  partial horizon compensation. Small fixation changes, breathing, turn
  lead and load response are estimates. User look acts after this pose.
* Drive a damped seat mode with specific force at the eye, tyre runout
  and broadband airframe vibration. The [fixed-wing review](https://www.mdpi.com/2571-631x/5/1/7)
  motivates separate broadband and engine terms. The [2026 seat-to-head study](https://www.sciencedirect.com/science/article/pii/S016981412600051X)
  discusses seated resonance in the 4–6 Hz band in rotorcraft. The
  4.8 Hz mode with damping ratio 0.55 and vibration gains are visual
  approximations. The 30 Hz pose samples cannot directly resolve head
  motion above 15 Hz. Shaft harmonics use the simulated crank phase.

## CPU checks

```sh
make -f Makefile -f research/traveler/seat.mk build/traveler-seat-test
build/traveler-seat-test
build/traveler-seat-test --trace
```

All 7,440 acquisition times, both difference signs where available, gave
14,871 cuts including 834 loaded starts. Peak errors were 1.2e−13 m,
1.8e−16 rad and 8.9e−16 rad of sweep or less. A 1 µs step reproduced eye
velocity within 5.2e−6 m/s and angular rate within 3.4e−6 rad/s. The first
full tick departed from tangent motion by at most 0.087 mm and 0.0033°.
Across 929 consecutive frame pairs the next live exposure differed by
2.47 mm and 0.091° at p95 with neutral controls. Immediate recentering
gave 0.214°. The full bounded eye box clears all 42,634 cabin triangles,
including moving controls, by at least 108.9 mm. One step plus view cost
about 0.20 µs over 500,000 iterations here.

`--trace` prints two sets of six columns at 30 Hz, first replay then trimmed
cruise. Each gives body-relative position in mm and pitch, bank, yaw in
degrees. Apply a fourth-order 4 Hz high-pass Butterworth forward and
backward to each column. Over the first 10 s of the landing the RMS was
(0.319, 0.240, 0.238) mm and (0.027, 0.021, 0.030)°. Cruise after the first
second measured (0.116, 0.100, 0.107) mm and (0.008, 0.006, 0.007)°.
Cruise is intentionally quieter. Tracking error and genuine head motion
both contribute to the reference.
