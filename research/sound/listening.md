# Hearing the pilot's inputs

## Repeatable listening conditions

```sh
make -f Makefile -f research/sound/lab.mk build/listen build/soundcost
build/listen flight | ffplay -f f32le -ar 48000 -ch_layout stereo -
python3 research/sound/character.py build/listen
python3 research/sound/assess.py build/listen --rough
```

The Python tools use NumPy, SciPy and pyloudnorm. The perceptual assessment
also needs MoSQITo. The game has no Python dependency. Save one build of
`listen` and pass both paths to `character.py before after --scene pull --ab pair.wav`
for a level-matched comparison. This applies one gain per recording.
The scores are always computed on the unmodified output.

A fixed-speed pull opens and closes the throttle without changing
range or wind. An orbit isolates the radiation pattern. The 14 s flight
actually runs the flight integrator through boost, bank and airbrake.
Steady cockpit, fin, unpowered and maximum speed cover four other cases.
Exclude the first second from stationary estimates. In each subsequent
second window the left channel with a Hann window, then divide the energy
of the strongest five contiguous DFT bins by the total in 39–1,199 Hz.
Report the median. This is a simple measure of spectral concentration.
It is not a standardized tonality metric or a prediction of annoyance.
The separate assessment matches loudness before estimating sharpness
and roughness. The [ECMA procedures](https://ecma-international.org/wp-content/uploads/ECMA-418-2_4th_edition_june_2025.pdf)
and [NASA's controlled interior study](https://ntrs.nasa.gov/citations/19870014728)
give reasons to separate these dimensions from playback level.
[Automotive engine order studies](https://saemobilus.sae.org/papers/a-detailed-study-evaluate-sporty-sound-character-passenger-cars-2024-26-0207)
suggest studying the changing balance of individual harmonics through
a manoeuvre. There is no single scalar target for a beautiful sound.

## External checks

* Blake Downward, [AeroSonicDB YPAD-0523 v1.1](https://zenodo.org/records/8368882), CC BY 4.0.
  Single-channel aircraft events from the four labels below, trimmed to
  the offset and duration in sample_meta.csv. Use one-second Hann spectra
  and integrate ±3 Hz around each identified peak. For the DH8C event
  the 85 and 171 Hz peaks are separated by about 3 dB at second 7.
  At second 9 the 75 and 149 Hz peaks differ by about 13 dB. The DA40
  event shows a strong 166 Hz second order and clear 83, 249 and 333 Hz
  components at second 14. The C172 and PC12 cases also show why
  background contributions and aspect complicate order identification.
  These are flyovers, with Doppler, microphone response and environmental
  noise. The engine does not reuse their frequencies or recordings.
  * `7C5B4D_2023-03-01_13-37-12_1_1.wav`
  * `7C7B5F_2023-04-25_15-28-41_0_1.wav`
  * `7C07CD_2023-03-01_13-39-41_1_1.wav`
  * `7C1C99_2023-04-24_11-37-35_2_1.wav`
* [ENODISE B2, ONERA](https://zenodo.org/records/8321964), microphone 17,
  measurements 65, 67, 69. The 35 Hz contribution in the single-propeller
  flow case also occurs in the flow-only recording. The 117 Hz order and
  its harmonics stand out separately. This motivated measuring the
  airframe sources individually before changing the wind.
* [Clean Sky 2 VOICI](https://zenodo.org/records/2660112), Falcon 2000LXS
  cockpit, 26 s beginning at 1,310 s. The median concentration is 3.8%.
  This different turbine aircraft has a processed response below 150 Hz.
  It is useful for contrast and would be a poor target for a Wyvern.

At the start of this study the Wyvern at 125 m/s, propeller speed
1,200 rpm and 50.8% shaft power had 44.35% spectral concentration
in the cockpit. The dominant order was 160 Hz, the sum of the blade
passage rates. In isolated builds the propeller pair produced −31.5
LUFS, turbine −41.3, exhaust −40.4 and airflow −43.9. The output pairs
had 0.980 correlation despite nominal stereo. The listening impression
was a stationary fan that got louder with power.

## Varying the encounter at fixed rpm

In [counter-rotation experiments](https://www.sciencedirect.com/science/article/pii/S0022460X23004200)
different interactions radiate at different angles. [Intermittency
measurements](https://www.sciencedirect.com/science/article/pii/S1270963826003123)
and [NASA's sound-quality synthesis](https://ntrs.nasa.gov/api/citations/20230002310/downloads/TUSQ_v8_final.pdf)
also motivated testing individual bursts of energy with the cyclic
pressure. The following is our low-cost model for the game.

Let A be the phase of a front blade passage reaching the rear row after
the convective delay, B the phase of the counter-rotating rear row and
D = A − B. From the existing B and D we can recover two further interactions
as 2D+B and 2D, instead of clocking separate oscillators. Each is evaluated
as a short, band-limited pressure pulse at the same mechanical phase, with
a quarter-turn offset for the 2D waveform. At 1,200 rpm this gives 240 and
320 Hz. Increased loading sharpens the wake, with a temporary accent when
power rises faster than a 240 ms running average. Airframe excitation and
blade-synchronous turbulence fill in between the orders. These coefficients
are mix choices. They do not reconstruct an original ASP.3 recording.

This stage kept propagation unchanged. The cockpit concentration fell to
17.31%, fin to 18.17%. The fixed-speed pull grew by 9.0 LU from low to full
power. In a separate constant-rpm test from 16% to 92% power, the 240 Hz
order gained 12.2 dB relative to the 160 Hz order. A first version made
steady cockpit roughness worse, 0.281 to 0.324. Reducing the shaft modulation
and broadening the excitation brought that back to 0.279 while keeping the
pull audible. Sharpness at matched loudness rose from 0.762 to 0.852.
The mixer took 77.8 ns per stereo frame on a 7840HS in one 20,000-block
run. The previous mix took about 70 ns. See [the acoustic
background](README.md) for the initial source models and earlier measurements.

## Both ears hear every source

[The structural binaural model](https://users.umiacs.umd.edu/~ramani/cmsc828d_audio/BrownDuda.pdf)
and [finite-distance extensions of Woodworth](https://pubmed.ncbi.nlm.nih.gov/25234890/)
motivate separating timing and spectral shadow. The listener is centred
on the camera, including the small left offset of the glasses. The rotor
hub and two exhaust tips each get a mono pressure history and two read
heads. The turbine core excites both outlets in phase. Their individual
turbulent jets each radiate to both ears. Split coherent amplitude in
half and uncorrelated amplitude by the square root of two.

For head radius a and range d put q = a/d. Let p be the dot product of
the source direction and the ear's outward axis. For p ≥ q there is
line of sight. Rationalizing the distance difference gives

    (path - d)/a = (q - 2p) / (1 + sqrt(1 + q(q - 2p))).

Otherwise the shortest ray touches the sphere, then follows a great
circle. Removing d before adding the arc gives

    (path - d)/a = asin(q) - asin(p) - q / (1 + sqrt(1 - q²)).

This form retains small interaural differences when d is large. Add d
back relative to the closest centre distance minus a. Only delay common
to all six paths is discarded. At the coldest simulated speed of sound,
2,048 samples per emitter allow over 12 m of path difference. The
Wyvern's largest source separation is about 6.1 m. Limit external inputs
before converting to sample indices.

Controls move the delay continuously, except on abrupt path changes over
1 ms. For a cut, crossfade two reads of the same source history over 12 ms, retaining the mechanical clocks. A one-pole shelf at each
ear approximates the head shadow. The cabin adds low-frequency structural
transmission and short, diffuse returns from each side. Their times use
the distance to the canopy rails and projection of the ear axis across
the wing. This is an approximation to [multiple transmission paths](https://pub.dega-akustik.de/DAS-DAGA_2025/files/upload/paper/427.pdf).
Gains and the 86 mm head radius are listening choices. No individual ear
shape, diffraction solver or measured Wyvern room response is assumed.

```sh
make -f Makefile -f research/sound/lab.mk build/listen build/sound build/soundcost
build/sound
build/soundcost
python3 research/sound/spatial.py build/listen --cruise
```

With a fixed aircraft and the pilot looking 83° right, high-frequency
pressure (>1.2 kHz) in the left channel led by 31 frames and 3.23 dB.
Looking left reversed the delay and gave 3.53 dB. Looking ahead gave
zero lag. The maximum absolute timing error against direct double
geometry over 20,010 source/ear pairs was 0.000005 sample. Inverting the
phase of a 1 kHz test wave by changing the path by 504 samples produced
a largest inter-sample step of 0.1305, the same as the uncut wave.

[Phase and roughness experiments](https://pubmed.ncbi.nlm.nih.gov/10335629/)
suggest testing relative pressure phase separately. We tried reducing
the once-per-passage envelope of the first three orders by opposing
successive complex cross terms, keeping the second phase and rotating
the third. This reduced estimated roughness only slightly and lost the
geometric phase of one interaction. We kept both geometric phases and
reduced the blade modulation of the turbulent bands instead.

### Longer listening check

Render 19 s, discard 1 s and match loudness over the remaining 18 s.
Report the mean DIN sharpness and mean of six three-second ECMA
roughness estimates for the left channel. Concentration is the median
of 18 one-second windows. Baseline uses the same steady observation
with the mixer from 4649bcf and the extended duration.

| View | Mix | LUFS | Concentration | Sharpness | Roughness |
| --- | --- | ---: | ---: | ---: | ---: |
| Cockpit | Start | −30.43 | 44.2% | .757 | .291 |
| Cockpit | With travel and enclosure | −33.26 | 21.2% | .755 | .290 |
| Fin | Start | −27.67 | 39.0% | 1.083 | .207 |
| Fin | With travel and enclosure | −29.86 | 17.9% | 1.074 | .198 |

The pull rises 10.1 LU and releases within 0.1 LU of its opening level.
Small differences in roughness are below the variation between intervals.
No claim of listener preference follows from the model. The mixer including
control changes cost 113.9 ns per stereo frame on the same laptop, 0.55%
of one core. In one isolated run the median and p99 time per 256-frame
block were 29.1 and 38.9 μs. Concurrent tests competing on a single logical
CPU produced wall-time outliers up to 12 ms. These are CPU cost and
scheduling measurements, with no guarantee of device latency.

### In the game

Use the identical flight to listen while moving the camera. The trace
opens in the cockpit, turns across the engine, banks under power, switches
to chase at 8 s, accelerates and returns to the cockpit at 13 s.

```sh
make -f Makefile -f research/sound/lab.mk build/fly build/sound-pass
build/sound-pass /tmp/sound.eft
build/fly --single --route 7 --replay /tmp/sound.eft --film /tmp/sound.mp4 \
    --size 1920x1080 --fps 60 --seconds 16
```

This uses route 7 in Olden. See [terrain credits](../../assets/SOURCES.md)
when sharing the result. The raw mixer can also be auditioned without
rendering using `listen turn` and `listen cuts` in the same format as above.

### One sound timeline for all film rates

The game exporter advances its controls at 240 Hz. Every picture now
carries a consecutive strip of observations, starting with the instant
shown. The capture queue keeps them with the image until its fence signals.
Each observation produces exactly 200 stereo frames. The last picture
also covers a full interval, so a recorded flight includes the otherwise
invisible tail of that interval. A shorter replay holds its last state.
The game accepts integer movie rates that divide the simulation rate.
The underlying Film writer still supports rational timestamps.

```sh
make -f Makefile -f research/sound/lab.mk build/fly build/sound-pass
research/sound/check-clock
```

With a camera cut half way through a one-second recording, all 48,000
stereo frames decoded from lossless masters were byte identical at 1,
24, 30, 60 and 120 fps. A separately recorded flight at 24 fps and its
replay at 60 fps also matched. Mute produced the same duration of exact
zero. These checks cover full playback of the same interval from a
fresh mixer, with matching starting conditions. They do not imply that
a seek reconstructs noise and filter histories before its start.
