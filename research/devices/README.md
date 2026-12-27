# Native flight controls

## Where input enters the game

[Devices](../../engine/devices.hpp) owns one optional SDL game controller and the relative mouse mode it requests. The host owns the SDL window and event loop. Construct `Devices` after opening the host and destroy it first. Use the same elapsed nanoseconds for the frame, input schedule and simulation. The [shared help rows](../../engine/devicesHelp.hpp) drive the F1 panel.

```cpp
fly::Devices input(host.window);
// Each frame, on the host's thread
SDL_Event event;
while (SDL_PollEvent(&event)) {
    host.handle(event);
    input.handle(event);
}
const auto action = input.frame(elapsedNs * 1.e-9, host.focused());
// Apply UI edges, choose speed, change camera, call input.reset() on relaunch.
input.prepare(timeline, elapsedNs, speed);
timeline.advance(elapsedNs, speed, [&](int64_t tick) {
    auto pilot = input.sample();
    // Record pilot here, then integrate at fly::Timeline::step.
});
```

Call `prepare` during pause too. It discards intermediate changes and retains the latest held state, avoiding a queued maneuver on resume. A manual step while paused can call `sample()` once. Pause world advancement separately on focus loss. `Devices` returns neutral flight commands while inactive and keeps quit requests. Frame actions are edges, with `looking` denoting current look activity. `mount` is a zero-based direct selection or −1. `pan` and `tilt` give radian increments, positive right and up. `zoom` counts wheel steps inward.

## Controls

| Intent | Keyboard or mouse | SDL controller |
|---|---|---|
| Pitch down / up | W / S or Up / Down arrow | Push forward / pull back on left stick |
| Roll left / right | A / D | Left stick horizontal |
| Yaw left / right | Q / E | Left / right trigger |
| Increase / decrease throttle | Shift / Ctrl, either side | Right / left shoulder |
| Airbrake, hold level | Space, hold L | B, hold X |
| Toggle cruise / glide, keyboard assist | G, H | |
| Cycle camera, select directly | C, 1–6 on row or keypad | A cycles |
| Look around, center | Right-click to toggle, middle click to reset | Right stick, Y |
| Zoom | Mouse wheel | D-pad up / down |
| Next region, reset | Tab, R | Back advances region |
| Pause, single-step | P, period | Start pauses |
| Half / double time | Left / right bracket | |
| Help, performance, flight telemetry | F1, F2, F3 | |
| Screenshot, record toggle, replay | F5, F6, F7 | |
| Fullscreen, vertical sync, quit | F11, V, Escape | |

Bindings use physical QWERTY positions. On French AZERTY these flight pairs are Z/S, Q/D and A/E. The six camera positions are cockpit, fin, port wing, starboard wing, chase and orbit. Keyboard pressure shaping defaults on. H bypasses that shaping and leaves the airframe springs in place. The [handling model](../handling/README.md) blends digital and analog each tick. Cruise starts with zero extra power. Shift moves the request from governed cruise toward full power in 2.5 simulation seconds. Ctrl brings it back. G closes the throttle and selects glide. Press G again to restore powered cruise.

## Calibrating the controller

The first SDL-recognized controller owns the aircraft. A second pad stays idle until unplug. Physical axis and button remapping uses SDL's [mapping format](https://wiki.libsdl.org/SDL2/SDL_GameControllerAddMapping) through `SDL_GAMECONTROLLERCONFIG` or [SDL_GAMECONTROLLERCONFIG_FILE](https://wiki.libsdl.org/SDL2/SDL_HINT_GAMECONTROLLERCONFIG_FILE). Set these in the launcher before SDL initializes the controller subsystem. Existing SDL mappings may include their own inversion or dead zones. Start from the [Linux unfiltered default](https://wiki.libsdl.org/SDL2/SDL_HINT_LINUX_JOYSTICK_DEADZONES) to avoid applying a second axial cutoff.

| Environment variable | Default | Effect |
|---|---|---|
| `FLY_GAMEPAD` | 1 | Set to 0 for keyboard and mouse alone |
| `FLY_SWAP_STICKS` | 0 | Exchange flight and look sticks |
| `FLY_INVERT_PITCH` | 0 | Reverse the pad's flight pitch |
| `FLY_INVERT_LOOK` | 0 | Reverse the pad's look pitch |
| `FLY_STICK_DEADZONE` | .105 | Inner radius, 0 to .45 |
| `FLY_STICK_LIMIT` | .97 | Radius reaching full deflection, .5 to 1 |
| `FLY_STICK_EXPO` | .56 | Cubic weight from 0 to 1 |
| `FLY_MOUSE_DEGREES` | .1 | Degrees per relative count, .001 to 2 |

Malformed or nonfinite environment values fall back to defaults. Use a little more inner radius than observed rest drift and an outer radius reached through a full rotation. After [SDL normalizes controller axes](https://wiki.libsdl.org/SDL2/SDL_GameControllerGetAxis), negative and positive stick extrema use their own denominators, 32,768 and 32,767. The [radial response](../../engine/controls.hpp) preserves the input direction. It maps radius between the two calibration limits to a unit interval, applies a cubic blend with a smooth onset over the first 9% of travel and saturates at the outer ring. This follows [Microsoft's normalized thumbstick guidance](https://learn.microsoft.com/en-us/windows/win32/xinput/getting-started-with-xinput) and [Hypersect's inner and outer calibration study](https://blog.hypersect.com/interpreting-analog-sticks/). Trigger travel is unipolar. Each trigger gets a 3% rest zone, full output at 97% and a soft start before the two demands subtract. The right stick tops out at 150°/s yaw and 110°/s tilt in wall time.

## Timing and safety

SDL's [keyboard state snapshot](https://wiki.libsdl.org/SDL2/SDL_GetKeyboardState) can miss a complete press and release between reads. Here [event polling](https://wiki.libsdl.org/SDL2/SDL_PollEvent) feeds a small history of state changes. The UI sees discrete edges on the frame that polled them. Relative mouse deltas add directly, including motion in the same poll as a click. A wheel uses fractional steps when available and observes the flipped flag. [SDL relative mode](https://wiki.libsdl.org/SDL2/SDL_SetRelativeMouseMode) flushes queued motion, so entering it waits until polling finishes. Click again to release the mouse and restore the active mount’s aim. Focus loss, flight reset and playback release capture. Changing live cameras keeps the latch.

The simulation follows [fixed-step event grouping](https://docs.unity3d.com/Packages/com.unity.inputsystem@1.17/manual/timing-optimize-fixed-update.html), with a further integration inside each 240 Hz tick. The scheduler uses the same integer remainder units as [Timeline](../../engine/timeline.hpp). Given a frame starting with remainder `r`, a transition `n` wall nanoseconds into the accepted frame occurs at `r + n × 240 × int(speed)`. Each piece of the tick contributes its exact fraction of a held digital command or curved analog deflection. Throttle integrates in simulation time. Unconsumed changes retain their scheduled positions through frames with no ticks and speed changes. Right-stick camera motion integrates in wall time, so pause and slow motion leave camera controls live.

The bounded queue has 128 slots of 24 bytes each. A 100 ms capped frame plus the longest unfinished quarter-speed tick spans under 118 ms. Multiple events with one SDL millisecond share a snapshot. A press released in that same timestamp gets one tick of duty because SDL2 leaves its duration unknown. Repeated taps on one control within that millisecond collapse. If a pathological burst exceeds capacity, the newest slot tracks the final state to preserve releases and `overruns()` counts replacements. Timestamp subtraction follows SDL's [32-bit wrap convention](https://wiki.libsdl.org/SDL2/SDL_TICKS_PASSED). Older events clamp to the start of the accepted interval. Future or out-of-order events clamp in queue order.

On focus loss, clear pending maneuvers, keys, drag, controller demand and pressure history. On re-entry, the [SDL 2.30 Wayland backend](https://github.com/libsdl-org/SDL/blob/release-2.30.0/src/video/wayland/SDL_waylandevents.c#L1018-L1073) synthesizes key presses for held modifiers. Shift and Ctrl in the focus-gain batch therefore remain disarmed. A user pressing either one during that same batch must release and press it again. Alt and GUI shortcuts never trigger game actions. A pad connects by [device index](https://wiki.libsdl.org/SDL2/SDL_ControllerDeviceEvent) and subsequent events match its [instance ID](https://wiki.libsdl.org/SDL2/SDL_JoystickID). A remap, attach or refocus takes a fresh state snapshot. Each held button or deflected axis group must return to neutral before it can command motion. Unplug clears the pad's contribution even within unfinished ticks. Keyboard state and the last committed power setting survive unplug.

## Verification

Run the following from the project root. `devices.ok` is part of `make check`. The timing and CPU experiments are opt-in. The shared workstation reserves a core for measurement.

```sh
.cache/reserved make BUILD=build-devices -s -j2 build-devices/devices.ok build-devices/devices_timing build-devices/devices_bench
.cache/reserved make BUILD=build-devices -s -j2 build-devices/engine/game.o build-devices/flightdeck_cpu.ok
.cache/reserved make BUILD=build-devices/clang CXX=clang++ -s -j2 build-devices/clang/devices.ok build-devices/clang/engine/game.o
env FLY_JOB=cpu .cache/reserved build-devices/devices_timing
.cache/reserved taskset -c 14 build-devices/devices_bench
.cache/reserved make BUILD=build-devices/san -s -j2 \
  CXXFLAGS='-O1 -g1 -std=c++20 -Wall -Wextra -Wpedantic -Wshadow -Wno-missing-field-initializers -ffp-contract=off -fno-omit-frame-pointer -fsanitize=address,undefined' \
  LDFLAGS='-fsanitize=address,undefined' build-devices/san/devices.ok
```

[Functional tests](../../tests/devices.cpp) passed optimized GCC and Clang builds and a GCC ASan/UBSan build on Ubuntu's SDL 2.30.0. The game translation unit compiled under both compilers. The flightdeck layout test passed with the shared help labels. No desktop or audio output was used. The SDL dummy video backend exercised a real event queue, a hidden window and a three-event capture sequence. [Virtual joysticks](https://wiki.libsdl.org/SDL2/SDL_JoystickAttachVirtualEx) exercised the controller subsystem, trigger range conversion, attach, detach, replacement, refocus while held and a live [mapping change](https://wiki.libsdl.org/SDL2/SDL_GameControllerAddMapping). The tests supply the full signed [virtual trigger range](https://wiki.libsdl.org/SDL2/SDL_JoystickSetVirtualAxis). These tests leave physical devices, OS-specific pointer confinement and switch-to-photon latency unmeasured.

- Replayed a two-second timestamped keyboard sequence through actual flight integration at 17 presentation rates from 10 to 1,000 FPS. Compared each alternate run to 1,000 FPS at quarter, half, normal and double speed. All 28,800 compared Pilot ticks matched exactly. Final positions and velocities matched on the same build.
- Checked mixed keyboard and thumbstick sub-tick takeover, half-speed analog control area, real-time camera travel at six rates, acceleration through a fractional speed change, 32-bit clock wrap, zero-tick frames, pause, re-entry and overflow recovery. A one-kilohertz state stream covering twenty 100 ms frames at quarter simulation speed retained its expected duty with no overruns.
- Swept 36 combinations of inner radius, outer limit and cubic weight across 32,769 radii in a non-axial direction. Deflection was monotone. Maximum distance from the intended radial line was 2.48 × 10⁻¹⁶.

### What changes with frame rate

SDL 2.30.0 [assigns timestamps in SDL_PushEvent](https://github.com/libsdl-org/SDL/blob/release-2.30.0/src/events/SDL_events.c#L1086-L1089) using integer milliseconds. Events read when the backend pumps can carry that pump's timestamp. The simulation cannot recover physical timing that never reached SDL. For an isolated comparison, [devices_timing](../../tests/devices_timing.cpp) generated six synthetic pulse widths of 1, 3, 7, 16, 33 and 67 ms at each of 100 offsets. H disabled pressure shaping for this measurement. Each result compares integrated pitch to the intended pulse width at normal speed. The latest-state baseline samples the current key once per rendered frame and reuses it on every due simulation tick. The second method stamps all transitions at the millisecond of the poll that saw them. The third supplies their true integer-millisecond timestamps.

| FPS | Latest-state RMS error | Latest-state losses | Poll-stamped RMS error | Poll-stamped worst error |
|---:|---:|---:|---:|---:|
| 30 | 10.322 ms | 320 / 600 | 9.257 ms | 33.000 ms |
| 60 | 5.581 ms | 238 / 600 | 4.473 ms | 16.000 ms |
| 120 | 3.850 ms | 168 / 600 | 2.593 ms | 8.000 ms |
| 144 | 3.260 ms | 144 / 600 | 2.946 ms | 6.000 ms |
| 240 | 3.300 ms | 144 / 600 | 1.829 ms | 4.000 ms |
| 360 | 2.099 ms | 108 / 600 | 1.462 ms | 3.167 ms |
| 480 | 2.207 ms | 108 / 600 | 1.258 ms | 3.167 ms |
| 1,000 | 1.599 ms | 104 / 600 | 0.000 ms | 0.000 ms |

The event-based reader lost zero isolated pulses in both modes. With original transition timestamps, worst duration error stayed under 10⁻¹⁰ ms across all rates. The largest remaining uncertainty is dispatch latency. At a slow poll rate, coalesced press/release pairs can be either under- or overrepresented by the one-tick fallback. New commands arriving just after the last complete simulation tick wait for the next one. Poll regularly on the video thread, including after long waits, and keep the interval from poll to simulation short. Record the resulting Pilot at the simulation boundary for reproducible replay.

### CPU and storage

[Microbenchmark](../../tests/devices_bench.cpp) on Ryzen 7 7840HS, CPU 14, GCC 13.3, `-O3 -ffp-contract=off`, SDL 2.30.0. Each case warms for 2,048 iterations and times 20,000 simulated 240 Hz frames individually with `steady_clock`. The table gives ranges of percentiles from three runs under shared system load. The timer pair remains included. Middle rows isolate the reader from SDL pumping. Keyboard edges and multi-axis stress use supplied timestamps. The last two cases also run SDL event pumping headlessly. The virtual case includes one virtual axis write.

| Main-thread case | p50 ns | p99 ns | Highest p99.9 ns |
|---|---:|---:|---:|
| Clock pair only | 20 | 21–30 | 70 |
| Idle, always read SDL clock | 70 | 90–101 | 221 |
| Idle, read SDL clock only for new transitions | 50 | 61–70 | 100 |
| Held pitch | 50 | 61 | 141 |
| One keyboard edge | 90 | 130–141 | 250 |
| 34 relative mouse events | 140–220 | 141–321 | 521 |
| Connected pad at rest | 70–90 | 71–120 | 321 |
| 24 axis events at four instants | 341–441 | 461–3,757 | 5,581 |
| Poll SDL, no pad | 1,042–1,052 | 1,513–1,573 | 8,385 |
| Poll SDL, moving virtual pad | 1,323–1,453 | 2,024–2,214 | 10,340 |

The idle fast path avoids an SDL clock read and directly submits a held state. Weighted mixing runs only for ticks with transitions. During mixed-device handover, only pad motion occurring while the relevant key pair is neutral contributes to that axis. In the slowest of these virtual-pad runs, the p99.9 value represents about 0.25% of a 240 Hz frame. CPU frequency and scheduler contention affect the tails.

The reader including Handling and the inline queue occupies 3,632 bytes on x86-64. The benchmark counted zero main-thread allocations per measured loop through executable ordinary `new` and `new[]` wrappers and [SDL allocation hooks](https://wiki.libsdl.org/SDL2/SDL_SetMemoryFunctions). Startup, hotplug, mouse-mode transitions, drivers, other threads and allocator paths outside those hooks are excluded. There are no input-side GPU resources. The check target includes the actual airframe integrator. The game translation unit was compiled separately against this API. Rendering, controller hardware, live Wayland and the full game loop require separate measurements.

## Chase in v0.3.0

[World-up and local follow modes](https://docs.unity.cn/Packages/com.unity.cinemachine%403.1/manual/CinemachineFollow.html)
illustrate the two useful reference frames. A fixed world-up construction
has ambiguous roll when looking straight up. The chase arm carries the
previous frame through the swing of the forward direction, following the
principle of [rotation-minimizing frames](https://www.microsoft.com/en-us/research/wp-content/uploads/2016/12/Computation-of-rotation-minimizing-frames.pdf).
A rate-limited correction toward the horizon loses influence at the poles.
A separate bank response grows through steep turns and recedes near
inversion. The parameters are specific to the Wyvern and its framing.
The camera twist travels with recorded views. Run `build/chase` to check a
bank sweep and vertical transitions at the flight tick rate.

### Placing head commands on the flight clock

[SDL2 mouse packets](https://wiki.libsdl.org/SDL2/SDL_MouseMotionEvent)
carry relative counts and a wrapping millisecond timestamp. Keep prefix
sums in a bounded window. Each tick consumes the difference between
successive prefixes. The unfinished interval and the stick contribute to
the final pose, and the wheel changes magnification once. If several
packets share the same poll time with no other clock samples, interpolate
the total across that frame. Their internal timing is unknowable.

`build/devices` checks 19,800 ticks with four clock speeds, 10–1,000
render frames a second and a timestamp wrap. Largest angular difference
against the timed stream was under 1e-8 degrees. With just a poll time
and constant hand speed, maximum error against the millisecond staircase
was 0.1834 degrees at 200°/s. A turn entirely inside one millisecond can
cancel. The test does not measure sensor or display latency.

On the 7840HS, two pairs of `build/devices_bench` runs gave median
121–130 ns before and 151–160 ns after retaining the times of 34 mouse
events, 50 ns idle and no heap allocations. These are input reader costs
and exclude the per-tick camera solve.
