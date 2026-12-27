# Replay of the Wyvern flight model

The replay clock counts completed physics steps. The saved input at boundary `k` belongs to the transition from `k - 1` to `k`. Record after calling `integrate`, using the actual `Pilot` passed to that call. Input-device mapping, focus handling and assistance are upstream of this boundary. Playback works without polling a joystick, regenerating turbulence or reading terrain for a wind query.

## Prior work and design choices

* [Glenn Fiedler, Fix Your Timestep!](https://gafferongames.com/post/fix_your_timestep/) and [Deterministic Lockstep](https://gafferongames.com/post/deterministic_lockstep/) motivate a clock with integer ticks and a complete command for every integration. The existing `Timeline` remains unchanged. Wall pauses, frame stalls and a user's time-scale choice affect when commands are recorded. They disappear from a replay at normal simulation speed.
* [Box2D 3.2 recording and replay](https://box2d.org/documentation/recording.html) describes seeding a recording with a complete snapshot, including private solver history. [Erin Catto's analysis of floating-point determinism](https://box2d.org/posts/2024/08/determinism/) and [Factorio's save/load tests](https://factorio.com/blog/post/fff-270) explain why checking a visible position alone misses important errors. A Wyvern checkpoint includes control springs and rates, actuator mode bits, lift separation, path-slope memory, propeller phase, engine power, cockpit lever and both unsaturated camera filter vectors.
* [Epic's replay streamers](https://dev.epicgames.com/documentation/en-us/unreal-engine/demonetdriver-and-streamers-in-unreal-engine) reconstruct the world by stepping forward from checkpoints. The single-aircraft state here is small, so every half second an independent checkpoint is affordable. Backward and distant seeks require at most 119 normal integrations at 240 Hz. Sequential playback also integrates the transition into a checkpoint and checks agreement there.
* [Gorilla](https://www.vldb.org/pvldb/vol8/p1816-teller.pdf), [Chimp](https://vldb.org/pvldb/vol15/p3058-liakos.pdf) and [adaptive streaming Elf*](https://ieeexplore.ieee.org/document/10949160/) exploit temporal coherence of binary floating-point samples. Here a small fixed group of input channels changes frequently, while most camera, weather and mode fields remain identical for many steps. One sparse channel mask covers a tick. The usual mask fits two bytes.
* [Stream VByte](https://arxiv.org/abs/1709.08990) separates control and data bytes. EFT3 applies this idea within one timestamp, selecting the smaller byte count of two exact residuals per changed 64-bit channel. Its application-specific choices and measured tradeoffs appear below. These experiments do not establish superiority over general-purpose time-series codecs.
* [RFC 8878](https://www.rfc-editor.org/rfc/rfc8878) describes independent zstd frames. The offline benchmark reports whole-file level-one zstd for a storage comparison. The production library has no extra linked codec or GPU dependencies.

## Use

Link `$(BUILD)/engine/trace.o` and `$(FLIGHT)`. Live and scripted flights use the same path. `engine/journey.cpp` uses this interface in the game.

```cpp
Trace log(16u << 20);
TraceInput input;
auto captureView = [&] {
    input.view = {uint32_t(mount), pan, tilt, verticalFov, distance};
    input.world = TraceWorld::capture(scene, region, timeOffset, renderer.optics.exposure);
    input.world.route = route;
};
captureView();
input.pilot = currentCommand;
log.begin(aircraft, input, timeline.tick, stabilization.memory());

// In the callback passed to Timeline::advance, once per tick.
input.pilot = devices.sample();
captureView();
integrate(aircraft, input.pilot, sampledWind, Timeline::step);
if (!log.push(aircraft, input)) {
    recording = false;
}

// In the render callback, after renderer.record has metered this image.
if (recording && !log.stamp(renderer.optics.exposure)) {
    recording = false;
}

// Outside the simulation callback, when stopping or exporting.
log.save("flight.eft");
```

Mount IDs 0–5 select cockpit, fin, port, starboard, chase and orbit in the current game. Angles are in radians and chase/orbit distance in metres. Camera controls are absolute values at tick boundaries, including any pan and tilt accumulated by the host. A zero-tick presentation frame cannot add a camera event. The next physics tick records the latest settings.

Supply `timeOffset` as a fixed origin for the scene clock. Playback reconstructs `scene.time = timeOffset + tick / 240 + fraction / 240`. An explicit `log.push(replacement, input, true, newSimTick)` records a respawn, teleport or change of map. This consumes one trace step and resets the camera filter to the new airframe rates. A nonconsecutive explicit simulation tick also forces a cut. Rebuild the relevant map and camera in the consumer. Strength and turbulence are optional metadata on `input.world` for continuing a live session. They need no resampling in playback.

```cpp
auto log = Trace::load("flight.eft");
log.verify(); // Optional full preflight for an offline comparison.
Playback player(log);
auto tail = player.at(log.ticks() > 5 * Timeline::hz
                      ? log.ticks() - 5 * Timeline::hz : 0);

constexpr uint32_t N = 60000, D = 1001;
for (uint64_t i = 0; i < log.frames(N, D); ++i) {
    auto s = player.frame(i, N, D);
    s.apply(scene, true);
    // Build scene.aircraft and scene.camera using s.aircraft, s.input.view
    // and s.stabilization. The filter has already advanced to the shown time.
}
```

`player.at(tick)` yields an exact boundary, including the final one. Its reference aliases the player's cursor. Copy it for retention. Each player borrows an immutable trace. `s.segment` is the index of the most recent replacement, so a frame that skips the cut can still detect the change.

`frames(N,D)` counts output timestamps in the half-open interval from zero to the trace duration. `frame(i,N,D)` computes the quotient and remainder of `i * 240 * D / N` using integers. A non-integer timestamp uses a fractional integration of a copy with the next recorded command and measured wind. The pose stays still across a cut up to the exact boundary. Rig motion takes the shorter route in pan and holds the old camera across a mount switch. Continuous weather and metering values interpolate. Fractional presentation never changes the next authoritative tick. This independent film sampler supports fractional rates. The current CLI exports rates that divide 240 and `Journey::sample` predicts a live fractional pose with the most recently available command and wind.

Pass the last known `renderer.optics.exposure` when capturing the tick. After the renderer calculates the actual exposure of the frame, call `stamp` to replace the current boundary's measurement. Repeated renders at one boundary overwrite just this reading. Between rendered boundaries the last measured values hold. For a simulation-only trace the measurement is optional. `s.apply(scene)` restores native auto/manual metering. `s.apply(scene, true)` requests a fixed shutter, gain and dynamic range compression from the recorded meter when available. GPU histogram bins, temporal image history, jitter phase, presentation cadence and audio DSP state are outside the flight trace. A flight replay alone cannot promise identical pixels or audio samples.

## EFT3 archive

All integers are little-endian. Doubles retain every binary64 bit, including signed zero. No object padding, pointers, compiler ABI or raw C++ bool representation enters the file. The two field lists in `engine/trace.cpp` define the order. The tick stream has a bounded allocation and a small seek index. It never silently overwrites earlier samples. A failed push seals a playable prefix until the next `begin`.

| Component | Layout |
| --- | --- |
| Header | Magic bytes 45 46 54 03, u16 240 Hz, u16 checkpoint interval, u32 transitions, u32 stream bytes, u64 FNV-1a checksum over the first 16 bytes, stream and tail |
| Initial record | Mask bits 46 and 1, complete snapshot at index 0 |
| Delta | u16 low 15 changed-field bits with an extension flag, optional u32 high bits, packed length nibbles, then residuals in increasing channel order |
| Checkpoint | Mask bit 46, i64 simulation tick, 46 complete input words including measured wind, 47 complete dynamics and camera words |
| Cut | Same as checkpoint with bit 0 also set, followed by the 47-word preceding state for divergence checks |
| Tail | 47 state words for the last completed state, including recordings ending between checkpoints |

The region occupies the low 32 bits of channel 15. The high half contains the itinerary route plus one, with zero meaning unspecified. Channels 40 and 43 store the auto-metering and temporal flags in bit 0. Bits 1 through 32 carry the requested and measured dynamic range compression as binary32. Existing streams without compression read back neutral values. Camera lag and angle together add 48 bytes per checkpoint. The full checkpoint takes 758 bytes. A cut with its preceding verification state takes 1,134 bytes.

For each changed channel the history stores the previous first, second and third differences of its **integer bit patterns**. All arithmetic wraps modulo 2⁶⁴. Let `d` be the new word minus the previous one. The candidate residuals are `d` and `d - (h1 + h2 + h3)`, a first and a fourth difference. Zigzag represents small signed differences in few bytes. The lower byte count wins, defaulting to the fourth difference on ties. Nibbles 0–8 give the length in bytes for the fourth difference. Nibbles 9–15 give one to seven bytes for the first difference. Words changed to irregular values usually benefit from the direct form. Smooth motion favors the fourth difference. Each changed sample advances its own history once, even when the residual is zero. A checkpoint clears all predictors and makes the block independently decodable.

The decoder checks file length, format, tick rate, masks, record count, valid checkpoint placement, numeric finiteness, boolean encodings and time continuity on load. [FNV-1a](https://www.rfc-editor.org/info/rfc9923/) catches accidental file damage. This local diagnostic format provides no authentication. Map IDs and camera IDs must be mapped through the caller's own valid options. A seek trusts an indexed checkpoint. Call `verify()` before a strict comparison to re-simulate from the beginning. It checks full state at each checkpoint, immediately before replacements and at the end. Saves use a temporary file followed by rename, with no promise of persistence after power loss.

A matching physics build, math environment, data and map selection are expected. Exact cross-platform results are outside this contract. The production flight integration uses library transcendental functions and the project builds with `-ffp-contract=off`. Physics or serialization changes require compatibility review. The early internal EFT1 and EFT2 prototypes lack some current cockpit or camera state. Production loading accepts only EFT3.

## Reproduce

From the repository root, on the shared Linux test host, run the following.

```sh
.cache/reserved make -s -f Makefile -f research/trace/lab.mk BUILD=build-trace -j2 \
    build-trace/trace build-trace/trace-cost build-trace/trace-allocation build-trace/trace-journey
env FLY_JOB=cpu .cache/reserved build-trace/trace .cache/trace/gcc.eft
env FLY_JOB=cpu .cache/reserved build-trace/trace-journey .cache/trace/olden.eft
env FLY_JOB=cpu .cache/reserved build-trace/trace-allocation
env FLY_JOB=cpu .cache/reserved build-trace/trace-allocation eager
.cache/reserved taskset -c 14 build-trace/trace-cost .cache/trace/fjord.eft
env FLY_JOB=cpu .cache/reserved python3 research/trace/packing.py .cache/trace/{fjord,olden,gcc}.eft
.cache/reserved make -s BUILD=build-trace -j2 build-trace/fly
research/trace/film-check build-trace/fly
```

The cost experiment uses the project's fjord elevation asset, adapted from © Kartverket under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). [Asset provenance](../../assets/SOURCES.md) records the source. It exercises `Wind::sample` and `integrate` on a one-minute profile. The 60 Hz meter values in that synthetic workload are varied test inputs. They are independent of a GPU histogram.

## Evidence from the integrated flight

The CPU test starts a recording after 48 steps of a turn, with the camera already corrected by 0.427748°. It exercises each of the six mounts separately and a moving ten-second sequence with a route change inside the Olden region. Each boundary is sampled at 0, 0.125 and 0.8125 of a tick where available. In-memory and disk playback match across 40,334 samples. An additional 2,048 indexed seeks provide 6,140 comparisons. Peak orientation and eye displacement errors were 0° and 0 m. All observed components matched bitwise, including the pilot-eye rig, clock, lever, propeller phase, sound pan and phase. All route IDs matched. Before preserving camera memory, starting mid-turn caused up to 0.69811° of disagreement. Storing only the region also lost the itinerary label after a jump within that region.

On the RTX 4060 Laptop GPU the still-image test under Vulkan validation produced byte-identical PNGs at three seconds. A separate 24-frame, 640×360, 60 Hz lossless fin-camera export exposed a temporal error that this still missed. The first frame agreed, then the meter was one frame late. RGBA PSNR was 51.119 dB across that sequence. The measured gain for frame two originally arrived at tick 725, after the displayed boundary at tick 724. Updating the current boundary after metering produced exact decoded RGBA equality on all 24 frames, including frame two. `film-check` compares the decoded frames with FFmpeg using the same build, route, cadence and 12-image warmup. The films use adapted terrain © Kartverket and contain modified Copernicus Sentinel data 2018. Different temporal history, a new frame cadence or a different graphics stack can change the pixels.

The standalone 4,357-step stress flight includes four replacements, seven display cadences, six export rates including 60000/1001, and 2,048 random seeks. On the same Linux machine GCC 13.3 and Clang 18.1 with `-O3 -ffp-contract=off` and a GCC `-O1` build with address and undefined behavior sanitizers produced identical 262,624-byte files. Additional tests cover signed zeros, subnormals, large exponent changes, hidden state divergence, truncation, corruption, finite field validation and exhausted budgets. A 2,048-step render-meter regression compares the archive byte for byte with a simulation that knows all final readings before recording each tick.

### Head motion in F4

Full records carrying a head checkpoint set bit 2 of the record kind
alongside bit 46. The sixteen binary64 channels follow the flight state,
before the prior state on a cut. They store pan, tilt, shoulder displacement
and residual rotation, each with its derivative. The seated controller
also sets bit 3 and appends four binary64 values for the pan and tilt
accelerations, shoulder angle and shoulder angular rate. At a half-second
stride the 20 values add 320 bytes per second plus the initial pose and
cuts. A recording has a single controller version. All 46 input
channels retain their layout. Sensor bit 34 marks an explicit look reset.
A mouse delta updates the target. Playback advances the physical state at
each aircraft step and checks it against any saved pose at the end of the
interval. A fractional prediction advances a copy.

EFT3 recordings with the earlier 16-value checkpoints retain the original
integrator for verification and seeking. Checkpoints without a head state
initialize the voluntary pose from the recorded angles. Older builds cannot
decode the extended checkpoint kinds.
