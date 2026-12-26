# Flying with keys

At 125 m/s a raw 83 ms roll key gives about 8.4° of bank. That makes a small turn correction difficult even though the aircraft's existing control spring is already smooth. The optional keyboard assist turns the duration of a press into a virtual stick or rudder displacement. A tap nudges the aircraft, a sustained press reaches the stop, and releasing lets the stick return to centre. Bank can persist after release, just as with an analogue stick in this simulation. Hold **L** for the separate level command. **H** switches to or from the raw keyboard response.

This is a game interface. The keys have no force sensors, and there is no measured S.4 stick-force curve or human pilot rating behind these choices.

## Where the shaping runs

`engine/handling.hpp` defines `fly::Handling`. The SDL device layer calls `handling.update(keyboard, analog, assisted)` once per 240 Hz simulation tick. The keyboard vector carries signed duty fractions in pitch, roll, yaw order, so a press spanning just one quarter of a tick still contributes. An active key takes its axis for the occupied fraction of the tick. The analogue command supplies the remainder. The other axes, power, brake, cruise and level flags pass through. The returned `Pilot` feeds the normal flight solver and can be recorded directly. `handling.reset()` clears history on focus loss and relaunch.

The existing flight model applies a critically damped 48 rad/s stick spring, a 52 ms angular rate response, speed-dependent roll authority and trim. Keyboard shaping reads no aircraft state, applies no forces and moves no camera. Both input modes preserve these dynamics. The raw option bypasses keyboard shaping only.

## Why press duration

[FlightGear's 2024.1 controls manual](https://flightgear.gitlab.io/getstart/release-2024.1/en/HTML/getstart-ench5.html) describes incremental control-surface keys. [Microsoft Flight Simulator 2024's keyboard response](https://docs.flightsimulator.com/msfs2024/retail/content-configuration/cfg-files/gameplay.cfg/) schedules these increments by airspeed. Here the aircraft already maps pitch to normal load, roll to an airspeed-dependent rate and yaw to a sideslip demand. A second airspeed schedule would change that mapping. A press-duration curve, as described in [Andrew Dotsenko's game controls discussion](https://www.gamedeveloper.com/design/designing-game-controls), provides fine and gross motions with one key.

For each axis the normalized displacement while held is

```
g(t) = a + (1 − a) s(clamp(t/T, 0, 1))
s(x) = x² (3 − 2x)
```

| Axis | Initial fraction a | Rise T |
|---|---:|---:|
| Pitch | 0.12 | 500 ms |
| Roll | 0.15 | 450 ms |
| Yaw | 0.18 | 400 ms |

The nonzero start supplies immediate movement on a short tap. The flat slope near each end avoids a jump in gain. Initial fractions and rise durations were chosen for small adjustments at cruise and full movement on a sustained press. For a held interval that crosses a tick boundary, sampling the curve at the nearest whole tick would alter the total demand. The code integrates it. Over a normalized interval with midpoint m and half-width h, the exact average of this cubic is s(m) + h²(1 − 2m). The implementation uses this identity for the deficit from full travel, which also handles crossing the end of the ramp. Using the local polynomial avoids subtracting nearly equal antiderivatives for very short intervals.

Simultaneous pitch and roll use independent demands. A physical thumbstick has a circular outer limit set separately by the device layer. There is no implicit auto-rudder in the keyboard mapper. The wind-axis flight controller already tracks slip and coordinated turn rate.

## How quickly should a roll stop?

The rise curve alone left nearly the original 878°/s² peak when releasing a long roll input. A second low-pass filter applied to the entire key command also retards the small taps. In the 125 m/s reversal probe a 50 ms first-order filter took 79 ms to reach 3°/s and 204 ms to reverse through zero. A 100 ms full-travel slew limiter added almost 5° of bank to a sustained 800 ms key press. Those are undesirable trade-offs for fine bank control.

[Bailey and Knotts' flight tests](https://ntrs.nasa.gov/citations/19910005040) distinguish stick feel from delays downstream of the stick. The [NASA HARV command-path discussion, page 9](https://ntrs.nasa.gov/api/citations/19990008184/downloads/19990008184.pdf#page=11) describes passing smaller inputs directly and slowing larger ones. The times here are specific to this simulated airframe and keyboard response.

The roll axis passes the first 15% directly and distributes the remaining pressure over four samples. The offline design follows the [linear programming approach to input shaping](https://lirias.kuleuven.be/retrieve/ef19a2aa-70f3-467a-b380-8577128fb202) and recent work on [distributed delays with constrained kernels](https://www.sciencedirect.com/science/article/abs/pii/S0005109824002140). The objective here is to minimize peak commanded roll acceleration on full reversal, subject to a 30 ms maximum mean delay, a single release peak and nonnegative coefficients summing to one. The unit sum preserves total demand. Positive coefficients keep the output inside the input range.

[`filter.py`](filter.py) reconstructs the aircraft's half-tick spring and full-tick rate lag with a fixed roll authority of 102°/s. A 25-coefficient optimization gives 713.0°/s² peak reversal in this linear model. Restricting the fit to four taps gives 717.5°/s² with 27.9 ms effective mean delay at full pressure. The 14, 18 and 24 tick delays use 0.14483, 0.10794 and 0.16269 of the excess. The current tick retains the other 0.58454. Only one 24-double history is needed. The last contribution arrives by 100 ms after release. Switching to raw control, taking over with an analogue axis, or resetting clears pending contributions. This filter has no state in the airframe, and no dependency on the graphics frame rate.

### Measurements with the nonlinear solver

These are 240 Hz simulations at 125 m/s, 700 m above sea level, in calm air. The reversal is 800 ms of full right roll immediately followed by 800 ms of full left roll. The probe evaluates the rotational terms α × r + ω × (ω × r) at each rigid camera mount r. The g values are the indicated component relative to the airframe datum, excluding translational acceleration and any optical stabilization. They do not measure total pilot load.

| Measurement | Raw | Assisted |
|---|---:|---:|
| Settled bank after 50 ms | 5.03° | 0.80° |
| Settled bank after 83 ms | 8.38° | 1.48° |
| Flight path change after 83 ms pitch up | 0.630° | 0.128° |
| Peak slip after 83 ms rudder | 2.41° | 0.51° |
| Settled bank after 600 ms | 60.34° | 41.10° |
| First 3°/s roll rate | 20.8 ms | 45.8 ms |
| Reversal to zero roll rate | 83.3 ms | 179.2 ms |
| Reversal to 90°/s opposite | 208.3 ms | 500.0 ms |
| Peak angular acceleration during reversal | 1767°/s² | 710°/s² |
| Cockpit eye, lateral | 4.70 g | 1.92 g |
| Fin camera, lateral | 9.30 g | 4.40 g |
| Port camera, normal | 18.33 g | 7.38 g |

The response cost is clearest on a fast reversal. Raw keys remain available for maximum response. These measured peaks describe the tested inputs. Gusts, recovery commands and other flight conditions can produce different accelerations.

After a 600 ms assisted key press to either side, peak sideslip during entry was 0.0742°. After ten seconds, the turn had lost 0.40 m and the heading rate differed from g tan(bank) / airspeed by 0.000042°/s. A separate 16 s trial crossed Olden with terrain-dependent wind, opposing bank entries and level recovery. At 37 and 239 presentation Hz it reproduced position, velocity, orientation, engine power and propeller phase exactly. The peak slip was 0.555° and the maximum height change was 9.26 m. Moving each of nine test presses across 99 fractional tick offsets changed integrated stick demand by at most 3.93 × 10⁻¹⁶ s.

## Pitch while rolling

A direct full pull combined with full roll exposed a coupling in the game's trim logic. The old additive command kept the neutral bank correction at the pitch stop. Around knife-edge the correction rapidly changes sign to support inverted flight. The resulting drop in requested wing load briefly reversed the aircraft's body pitch rate even with full aft input. The [NASA discussion of command augmentation](https://ntrs.nasa.gov/api/citations/19800020743/downloads/19800020743.pdf#page=17) distinguishes commanding load and rate from directly commanding a surface. This simulation already uses load demand, so the aircraft owner changed `trim.hpp` to interpolate from the neutral demand to the existing signed load limits. Aerodynamics, stall, thrust and incidence limits still determine the achieved response. Full forward command in upright flight now requests −3 g, previously −2.5 g.

At 700 m, calm air, starting wings level with full direct pull and roll, these are samples at 120° wind-axis bank. Rates are about the aircraft's lateral axis.

| Starting airspeed | Old body pitch rate | Revised rate | Old wing load | Revised load |
|---:|---:|---:|---:|---:|
| 125 m/s | −1.0 °/s | +19.9 °/s | 2.34 g | 3.77 g |
| 155 m/s | −4.4 °/s | +24.0 °/s | 2.46 g | 5.43 g |
| 171 m/s | −1.1 °/s | +21.3 °/s | 2.37 g | 5.44 g |

The revised model passed the existing trim, turn and handling probes, including steady inverted cruise, a loop reaching 816 m above entry and stall recovery. This result only describes the in-game load-command controller.

## Level engagement

The original level command added a roll rate after the stick spring. In a 60° bank at 125 m/s, pressing level reached 156.2°/s, well above the manual roll authority at that speed. The change to angular rate caused a larger camera transient than the reversal test. The distinction between initial engagement and subsequent tracking is useful here. [FAA AC 25.1329-1C, chapter 3](https://www.faa.gov/documentLibrary/media/Advisory_Circular/AC_25_1329-1C.pdf#page=30) discusses this distinction for transport aircraft. This game has no certification or training application.

The aircraft owner integrated `recoveryInput` in `rates.hpp`. The level command now moves the same sprung stick as a manual input. It predicts the bank accumulated while the roll rate decays by adding the rate time constant times the measured roll rate to the current bank. In a linear, unsaturated roll model this cancels the 52 ms rate lag, leaving the characteristic polynomial s(s + ω)² + kω². The dominant roots coincide at −ω/3 for k = 4ω/27, using the existing stick frequency ω. Saturation and changing flight conditions still matter, so the probe measures the resulting nonlinear system. Pitch recovery inverts the normal-load map to request the corresponding stick movement. Both corrections fade as the pilot takes over the respective axis. A full input retains its authority.

| From a steady 60° bank at 125 m/s | Earlier | Revised |
|---|---:|---:|
| Peak roll rate | 156.2°/s | 100.6°/s |
| Peak roll acceleration | 2955°/s² | 874°/s² |
| Rotational contribution at cockpit eye, lateral | 7.92 g | 2.34 g |
| Time to within 1° of level | 0.81 s | 0.81 s |

The 216-case calm matrix spans six airspeeds from 65 to 171 m/s, 12 banks through full inversion, and initial flight path angles −20°, 0° and +20°. All runs reached less than 0.1° bank error and less than 0.2 m/s vertical speed by 20 s. Lower roll authority makes recovery from inversion slower at low speed. At 65 m/s, the longest time to remain inside 1° was 3.49 s, previously 1.55 s, and the greatest height loss was 165.4 m, previously 133.3 m. Across the entire matrix the largest loss was 201.4 m. Level recovery does not sense terrain.

## Switching to glide after using power

The zero-boost glide test originally started at idle. A second trial started at full boost and selected **G**. The stick and lever springs approach their targets asymptotically. Here the boost lever reached a subnormal value of 6.917 × 10⁻³²³ and stayed there. The exact idle check never selected best-glide trim. Starting at 3500 m and 125 m/s, the earlier model finished 160 s later at 133.55 m/s, sinking at 19.92 m/s.

The updated `Controls::update` seats the lever at idle only when glide is selected, the requested boost is zero and the closing spring has reached the last 1% of travel. This matches the flight display's idle indication and leaves positive throttle requests untouched. No process-wide floating-point mode changes are needed. The lever reached idle after 0.392 s with engine power still at 61.2%. After 160 s the aircraft was at 95.46 m/s, sinking at 8.28 m/s. The engine's separate lag remains active throughout.

## Cost

The mapper stores 224 bytes per input reader, including 192 bytes for the roll history. An active roll reads three previous samples and writes one. At rest it skips history access. There are no allocations or graphics commands. Timings below are nanoseconds per mapper tick on the Ryzen 7 7840HS, pinned to logical CPU 14, GCC 13.3 with `-O3 -ffp-contract=off`. Each percentile describes 401 batches of 2048 updates after 12 warmup batches, including reading scripted keys and a checksum. The machine was shared. These are batch averages and exclude SDL, physics and frame presentation.

| Script | Median | p95 | p99 |
|---|---:|---:|---:|
| Neutral | 2.77 | 2.78 | 3.38 |
| Roll and release | 5.05 | 7.16 | 7.90 |
| All axes with assist | 9.25 | 9.38 | 13.05 |
| All axes raw | 2.20 | 2.22 | 2.33 |

The original ring used modulo for every index. Keeping the idle fields in the first 32 bytes and wrapping the cursor with a bounded selection took the median roll cost from 5.44–5.47 ns to 5.05–5.11 ns in a paired forward/reverse trial. The table shows the first run of the revised implementation. An earlier comparison found that a smaller float ring cost more in conversion time than it saved in memory access, and a 32-entry masked index increased storage without a consistent speed gain.

## Reproduction

From the repository root with the usual dependencies and the Olden height asset available, run

```sh
make -s -j2 BUILD=build-handling \
    build-handling/handling_keys build-handling/handling_probe
build-handling/handling_keys
build-handling/handling_probe
build-handling/handling_probe --level
build-handling/handling_probe --matrix
build-handling/handling_probe --bench
```

The optional offline fit runs with `python3 research/handling/filter.py` and uses NumPy and SciPy. Both the game and C++ tests are independent of these packages.

The regression program is also part of `make check`. It passed with GCC 13.3 and with Clang 18.1.3 using AddressSanitizer and UndefinedBehaviorSanitizer. The separate SDL device test passed with dummy audio and video drivers, including virtual gamepad takeover and focus changes.

Olden terrain is adapted from [© Kartverket under CC BY 4.0](../../assets/SOURCES.md). The gust scenario queries the actual wind field and checks point clearance above relief. The replay starts from an identical sequence of simulation-tick inputs, independent of OS event timestamps. It does not measure live input latency, display response or human preference.
