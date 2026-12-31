# Listening in flight and through the glasses

## What the camera records

In `118a3ce`, F4 never reached the mixer. Both views added a wind signal at
the microphone. The gain controller's lowest knee was 0.24 while the entire
minute over Geiranger peaked at 0.101. Turning the camera moved the ears
with the off-centre lens.

The Wyvern listener now follows the centre and right axis of the pilot's
skull. Both maps pass the selected mode to live playback and film.
[Meta's 1080p glasses](https://about.fb.com/news/2023/09/new-ray-ban-meta-smart-glasses/)
use five microphones. In a [2025 comparison with in-ear microphones, figures
11–14](https://angelofarina.it/Public/papers/345-I3DA2025_Binaural.pdf#page=4),
the array retained directional timing with smaller level differences.
At 1 m and roughly 90°, the plotted 4 kHz differences are about 11–12 dB
in-ear and 8–9 dB on the glasses. Our [source filter](../../engine/spatial_sound.hpp)
measures 10.93 and 8.78 dB, with identical path delays. The recorded
500 Hz difference is 2.19 dB. The model is symmetric. The measured
asymmetry needs more evidence.

The [F4 electronics](../../engine/wearable_sound.hpp) model venting, AC
coupling and a shared level detector. A 20 dB difference at 160 Hz yields
15.53 dB after settling. The 40 Hz response is 5.55 dB below 160 Hz at
low drive. These are engineering choices. The product's internal transfer
functions are unknown. Both modes retain the output overload guard.

## Aircraft and terrain

[Forward-flight research](https://www.cambridge.org/core/journals/journal-of-fluid-mechanics/article/aeroacoustics-of-a-forwardflight-propeller-ingesting-small-and-largescale-turbulent-wakes/A5505DD7A3BF5E50F8507C417F02DDED)
and [2026 wind-tunnel measurements](https://doi.org/10.2514/6.2026-3223)
motivate a broader wake encounter under disturbed inflow. Gusts, slip and
incidence alter the balance between pulses and turbulence while the two
rotors keep one clock. The loaded panels respond to pressure. Slipping
joints produce short creaks that die away during a steady pull. These
surrogates cannot calibrate an actual Wyvern's cabin sound pressure.

The former left and right cliff taps at 90 m over open water arrived
around 32 and 43 ms. [Flyover measurements](https://link.springer.com/article/10.1007/s13272-026-00947-1)
and [moving-source auralization](https://ntrs.nasa.gov/citations/20230016974)
motivate computing the extra path before mixing. The [terrain query](../../engine/terrain_sound.hpp)
mirrors source position and velocity in a local plane. It solves the sound
travel time back to emission, subtracts direct travel time and scales
pressure by the direct-to-reflected distance ratio. At the start of
Geiranger the sea return arrives 556 ms later, with no side banks.
Only facing slopes along the surveyed cross-section can add lateral paths.
Kerrville uses the local wheel support plane. Seeks invalidate the delay
history in constant time.

The solver assumes locally constant air velocity and a point emitter.
It approximates bank position along two transects and omits diffraction,
late scattering and paths beyond 1.30 s. It fades out between Mach 0.7
and 0.9 as the single-arrival approximation breaks down.

## Sustained flight

Each run uses one minute of neutral controls in the game journey at 240 Hz.
Discard the first second, apply a Hann window to each remaining second and
report the median share of left-channel 39–1199 Hz energy in the strongest
five contiguous bins. The final two columns give stereo 5–20 kHz power
in dBFS. These measures track a persistent tone and upper-band noise.
They cannot establish listener preference.

| Route and view | 56196c0 | 118a3ce | Revised | 118a3ce upper | Revised upper |
|---|---:|---:|---:|---:|---:|
| 2 · Geiranger cockpit | 20.68% | 28.16% | 14.02% | −75.1 | −77.3 |
| 2 · Geiranger F4 | 20.68% | 28.16% | 15.50% | −75.1 | −74.8 |
| 1 · Oldedalen cockpit | 19.72% | 19.77% | 14.42% | −77.1 | −79.2 |
| 5 · Green River chase | 17.78% | 17.89% | 14.49% | −61.0 | −63.1 |
| 8 · Vatnedalsvatnet port | 20.30% | 20.30% | 19.66% | −61.0 | −63.1 |

Three seconds of decoded 8 fps Geiranger film matched the 240 Hz
device-free run byte for byte in each mode. The full minute matched
between modes on both older builds. The side view retains a prominent
80 Hz blade order. At Geiranger, F4
raises the upper band 2.5 dB versus the revised unaided view. An actual
Kerrville film from 23.5 to 29.5 s measured −30.03 and −30.00 LUFS after
warmup. The full clip peaks were −15.50 and −18.33 dBTP respectively.

On a shared Ryzen 7 7840HS, median thread time across three runs of
20,000 × 256 stereo frames was 127.0 / 166.1 / 166.6 ns per frame for
Wyvern and 174.1 / 224.3 / 217.5 for Traveler in the table's build order.
The updated stress test drives all three paths and alternates F4.
Median p99 wall time was 68.8 and 84.8 µs per block, against 5,333 µs.
The extra history costs 256 KiB per mixer. Hardware latency is unmeasured.

## Reproduce

Use the [listening dependencies](listening.md) and FFmpeg. Low video
rates keep this audio check inexpensive. Each second still includes all
240 observations and 48,000 stereo frames. The optional WAV uses a single
loudness adjustment per take and half a second of silence between takes.

```sh
make build/fly build/sound build/soundcost
build/sound
build/soundcost
build/soundcost traveler
for mode in no-glasses glasses
do
    build/fly --single --route 2 --mount cockpit --"$mode" --size 384x216 \
        --fps 2 --seconds 60 --film "$mode.mkv"
    ffmpeg -i "$mode.mkv" -map 0:a -c:a pcm_f32le -f f32le "$mode.pcm"
done
python3 research/sound/character.py --pcm no-glasses.pcm glasses.pcm --ab pair.wav
```
