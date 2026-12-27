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
