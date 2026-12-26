# Listening to a Westland Wyvern S.4

The player can spend an hour at governed rpm. How can we give them clear cues
about airspeed, engine load, the edge of a stall and the surface beneath them
while keeping that long cruise comfortable? All signals here are synthesized in
real time. There is no recorded aircraft sound, music track or network service.

## 1 · Getting one flight observation to the callback

[Doumler](https://timur.audio/using-locks-in-real-time-audio-processing-safely)
describes the cost even of unlocking a contended mutex on an audio thread.
The [Boost.Lockfree overview](https://www.boost.org/doc/libs/latest/doc/html/lockfree.html)
distinguishes a queue of events from a single value with three slots.
[Adema's tests](https://r18a.nl/triple-buffering/) cover the risk of a writer
lapping a reader. Here the payload is a *snapshot* of one aircraft and one
listener. Obsolete observations can be dropped.

[SoundMailbox](../../engine/audio.hpp) uses a read slot, write slot and transit
slot, each on its own cache line or lines. An atomic exchange moves ownership.
Its release half makes prior access to the outgoing slot happen before the
other thread reuses it. Its acquire half makes prior access to the incoming
slot visible. Only a reader clears the fresh bit, so a relaxed test can skip
the exchange on unchanged blocks. A stale test at worst postpones a new
observation for a block. The producer cannot recycle the slot that the
callback is holding. Both sides do bounded work. An always-lock-free atomic
is checked at compile time. No retries, waits or growing queues.

[Contention test](../../tests/soundmail.cpp), GCC C++20 with -O3 on CPUs
14 and 15, one physical Ryzen 7 7840HS core. Three runs of 300,000 publishes
each took 17.3–18.2 ns per publish including the concurrent reader, with
zero incoherent or backwards reads. The reader also holds its first slot
through nine publications and checks repeat reads without an intervening
write. Timings are local observations, with no timing gate in the test.

Clang ThreadSanitizer also completed 300,000 publishes without a report.
GCC ThreadSanitizer failed during startup on this machine with an unexpected
memory mapping. Only the Clang run provides sanitizer evidence.

## 2 · Playback clock and device lifetime

[SDL2's open contract](https://wiki.libsdl.org/SDL2/SDL_OpenAudioDevice)
allows the callback to keep its native float format across backend changes.
At 48 kHz, stereo, one simulation tick at 240 Hz is exactly 200 frames.
A requested 256-frame device block lasts 5.33 ms. The callback derives its
actual size from SDL every time. The game publishes the initial observation
*before* unpausing. All ownership, device calls, allocation and shutdown waits
stay off the mixing thread. An explicit one-block fade precedes
[closing the device](https://wiki.libsdl.org/SDL2/SDL_CloseAudioDevice),
which joins the callback before its state is released. Missing audio devices
are recoverable and a game that never starts playback still closes cleanly.

The [device test](../../tests/audio.cpp) forces SDL's dummy driver inside the
process, including when launched manually. It opens twice, verifies initial
pause, processes at least eight blocks with changing power and mute, then
checks subsystem teardown. First run with a silent test mixer passed 2,048
frames at 48 kHz. Driver latency and hardware underruns remain unmeasured.

## 3 · Boundary layer, speed and pressure

The 2026 [real-time cabin synthesis paper](https://doi.org/10.1177/09544100261451539)
uses physical scaling curves with identifiable coefficients, including
transient behavior. [DLR's latest full-scale study](https://elib.dlr.de/228612/)
highlights uncertainty near the cockpit. A particularly useful empirical test
comes from [Jansen et al., DAS/DAGA 2025, figures 6–9](https://pub.dega-akustik.de/DAS-DAGA_2025/files/upload/paper/125.pdf).
Their sensor at the side of a model cockpit measured about 7 dB more low
frequency energy and 15 dB more high frequency energy as speed rose from
30 to 60 m/s. These are trends from a different aircraft and bare pressure
sensors. They do not establish the S.4's sound level or canopy transmission.

[Airflow](../../engine/sound.cpp) combines a common low pressure field with
left and right higher-frequency eddies. Filter centres move with true airspeed.
The upper bands also move with incidence. Levels follow dynamic pressure
relative to 100 m/s at sea level with independent soft knees. The low band
has a gentler slope. A two-time-scale random envelope and the measured
change of the 3D wind field against a 120 ms moving average keep the sound
alive without short loops. A steady crosswind alone cannot register as a gust.
The initial design leaked too much of the common low filter into the upper
band. A low-pass on that path and a second pressure knee improved the match.

| 30 → 60 m/s, no engine | Initial mix | Refined mix |
| --- | ---: | ---: |
| 100–250 Hz | +6.4 dB | +7.4 dB |
| 2.3–5 kHz | +9.9 dB | +15.8 dB |
| 5–10 kHz | +9.8 dB | +15.7 dB |

Seven seconds following one second of warm-up per speed. Welch power spectra
at 48 kHz, 16,384 samples per segment, both channels averaged. The permanent
[test](../../tests/sound.cpp) uses a first difference as a cheaper upper-band
proxy. At this stage the first difference rose 15.3 dB and overall RMS 7.8 dB.
At 125 m/s, L/R correlation was 0.45 and changing density from 1.225 to
0.6 kg/m³ lowered the mix by 2.8 dB. The [cost test](../../tests/soundcost.cpp)
on CPU 14 measured 14.1–14.8 ns per stereo frame in three runs of 20,000
256-frame blocks, about 0.07% of one core for this layer and control clock.

Noise comes from [SplitMix64](https://gee.cs.oswego.edu/dl/papers/oopsla14.pdf)
using both 32-bit halves of a draw. The filters are trapezoidal state variable
filters. [McClellan, DAFx 2026](https://dafx26.mit.edu/assets/papers/DAFx26_paper_28.pdf)
analyzes stability during modulation. An eight-frame control quantum lets
us retune them smoothly 6,000 times a second and keep exact subdivisions
of the simulation and playback clocks. Identical control streams produce
bit-identical samples across arbitrary callback partitions.

## 4 · Hearing a wing approach stall

[Recent low-speed acoustic experiments](https://www.sciencedirect.com/science/article/pii/S2590123025036151)
find the noise shifts lower as flow separates. [Sicard et al.](https://perso.ensta.fr/~cotte/files/Sicard-et-al-aiaa2024.pdf)
report a broad light-stall signature and a deep-stall peak near a projected
Strouhal number of 0.17. Their measurements concern a section in a wind tunnel.
A complete airframe will have different modes and coherence.

The model takes the actual [wing](../../engine/wing.hpp) incidence relative to
the cambered zero-lift angle and uses the appropriate positive or inverted
limit. A faint shiver grows before that limit, so easing the stick reduces it.
The next layer follows flight-model separation, including its relaxation time.
We estimate the rate of wake fluctuations from 0.17 times speed divided by
the projected mean chord. On this 2.46 m mean chord that rate may be below
the audible range. A resonant random envelope at the estimated rate modulates
two audible panel bands. It avoids adding inaudible bass or imposing a metronome.

At 65 m/s with the prop stopped, two-second RMS for attached, incipient and
deeply separated flow measured −36.4, −32.5 and −28.4 dBFS at this stage.
Inverted onset rose 3.8 dB. In a separate 31-second test at 0.45 rad incidence,
the peak modulation of 5 ms mean-square energy was 8.3, 11.3 and 15.3 Hz at
55, 65 and 85 m/s. The broad bands were centred on 8.7, 10.3 and 13.5 Hz.
The varying-incidence benchmark measured 21 ns per stereo frame total.

## 5 · Roll, sideslip and drag

A local rolling velocity of angular rate times span station changes the
incidence on opposite wings in opposite directions. We use 40% of full span
as a representative outboard station and project the resulting stereo offset
onto the camera right axis. The side bands move toward the descending wing.
The common bass stays in place. A held bank in coordinated flight has no
permanent artificial pan, while a sustained pull increases low pressure.
A sideslip also biases the side-window bands leeward. That direction is a
design inference from [yawed-flow window measurements on a vehicle](https://saemobilus.sae.org/papers/effects-unsteady-flow-conditions-vehicle-cabin-external-noise-generation-2015-01-1555).
An S.4 canopy test would be needed to calibrate it.

The flight model's brake adds drag. A speed-dependent pair of broader edge
bands follows actual actuator deflection. Far-field research on
[flap noise in 2026](https://www.sciencedirect.com/science/article/pii/S0003682X26000848)
and [flight measurements at different flap angles](https://www.mdpi.com/2226-4310/12/12/1047)
support stronger broadband energy with speed and deployment. The model
starts with amplitude proportional to the cube of equivalent speed, then
compresses it for a game mix. These bands are an approximation of drag
noise and imply no particular flap geometry.

Isolated airflow at 125 m/s gave right-minus-left levels of +2.1 and −1.9 dB
at ±1.68 rad/s. Looking aft flipped the first result to −1.9 dB. A positive
0.11 rad slip gave −1.9 dB. Full brake increased overall airflow by 3.0 dB.
Airflow, buffet and control under movement measured 28.4 ns/frame total.

## 6 · Two rotors, one shaft clock

The [S.4 Pilot's Notes, sections 8–9](https://www.scribd.com/document/646343033/Wyvern-s4-Small)
describe the 7,800 rpm flight governor and 8,000 rpm takeoff setting.
[Engine History's Wyvern survey, page 17](https://www.enginehistory.org/members/Convention/2012/Presentations/Fey/Contra-Rotating03.pdf)
reports 13 ft diameter. The [simulation](../../engine/propulsion.hpp) assumes
6.5 to 1 reduction, giving 1,200 to 1,231 rpm at the propeller. I could not
establish an exact production ASP.3 gear ratio. The sound follows the
simulated shaft and uses the same [row spacing, radius and angular offset](../../engine/wyvern.hpp)
as the visual model. Flight idle retains governed speed.

[NASA's open-rotor review](https://ntrs.nasa.gov/api/citations/20150022391/downloads/20150022391.pdf)
and [contra-rotor experiments](https://www.sciencedirect.com/science/article/pii/S0022460X23004200)
predict different directions for the strongest blade and interaction tones.
The [2026 coaxial study](https://www.sciencedirect.com/science/article/pii/S1270963826004049)
also reports a pronounced twice-sum blade-vortex component. With four blades
per row, each row passes at 80 Hz in cruise. A front wake reaches the aft row
after travelling 0.475 m through local airspeed plus induced velocity.
Subtracting the oppositely spinning row angles at those times yields an
eight-per-revolution pulse at 160 Hz, with a 320 Hz harmonic. Power alters
blade loading even when the governor holds rpm.

[Recent comparisons with flyovers](https://link.springer.com/article/10.1007/s13272-026-00945-3)
and [the 2026 multipole expansion](https://arxiv.org/abs/2603.19120) highlight
the contribution of radial loads and angle. We use a compact rotating-source
approximation, taking [NASA's effective radius](https://ntrs.nasa.gov/api/citations/20205004236/downloads/20205004236.pdf)
of 0.8 times the blade radius. Radiation of the fourfold mode uses
J₄(4 M sin θ), with M evaluated at that radius. Observer azimuth shifts
both row phases in the same angular sense while they counter-rotate.
Path difference scales with air temperature. A separate hub component
represents structure and nonuniform installation loading near the axis.
Interaction radiation peaks forward and aft.

The row pulse harmonics use h J₄ₕ(4h M), normalized by the first order, at
representative Mach 0.585 for the front and 0.650 for a sharper rear pulse.
Their shape is fixed within a revolution. The blade-to-blade asymmetry, wake
envelope, installation term and absolute mix levels are design choices.
These modes omit radial or chordwise integration and have no calibrated S.4
sound pressure level. [orders.py](orders.py) reproduces the weights and checks
the normalized series against a longer independent sum. The maximum absolute
series error is 1.42 × 10⁻⁶ in double precision for M from 0 to 0.86.
Linear interpolation on 512 samples has 9.72 × 10⁻⁶ RMS error at order one
and 9.72 × 10⁻⁴ at order ten, whose rear-row weight is 0.001.

With a 125 m/s flow, 75% power, projected 80 Hz level exceeded 160 Hz by
9.7 dB broadside at zero azimuth. Along the axis 160 Hz led by 8.4 dB.
At takeoff rpm 82.051 Hz led 80 Hz by 29.8 dB in a two-second projection.
These measurements isolate the tonal propeller and airflow stage. The
cumulative cost here was 39.1 ns per frame. A 64-bit phase accumulator
and short interpolated angular offsets avoid phase jumps on camera cuts.

## 7 · Turbulent blade passages

A pressure tone alone misses the rush of the wake. [NASA's changing-flight
auralization work](https://ntrs.nasa.gov/citations/20240009441) maintains
periodic and broadband sources through flight-state transitions. Their
[2025 sound-quality method](https://ntrs.nasa.gov/api/citations/20230002310/downloads/TUSQ_v8_final.pdf)
includes amplitude modulation of shaped random noise. [Rotor tests at
Bristol](https://research-information.bris.ac.uk/files/434102777/Forward_tilting_angle_effect_on_propellers_acoustics_Accepted_1_.pdf)
also indicate sensitivity to oblique flow. Here the helical tip speed divided
by a representative 0.20 m outboard chord sets the frequency scale for wake
and blade-edge noise. Incidence, blade Mach number and power alter the
excitation. The actual row and crossing pressure waves modulate the two bands.

An isolated static full-load test at 1,200 rpm compared normalized cyclic
power in the 1–6.5 kHz band over 11 seconds. The 80 and 160 Hz coefficients
were 0.433 and 0.296 broadside, and 0.405 and 0.406 on axis. Neighbouring
79, 81, 159 and 161 Hz bins stayed below 0.015. At 125 m/s on axis, changing
shaft power from zero to one raised overall RMS from −28.4 to −22.3 dBFS
without detuning either rotor. Cumulative cost was 45.8 ns/frame.

## 8 · Turbine shaft, reduction drive and compressor

[NACA's Python report](https://ntrs.nasa.gov/citations/19930086856) places
the compressor on the turbine shaft. [The Engineer, 19 August 1949, p.196](https://graces-guide-s3-live.s3.amazonaws.com/gracesguide/e/e8/Er19490819.pdf#page=10)
specifies five low-pressure rows of 36 blades and nine high-pressure rows
of 70, and a carrier turning 2,500 rpm at an 8,000 rpm shaft speed.
These are early-engine data. The same article describes 11 ft propellers
and a 0.135 output reduction. It cannot settle the later S.4 reduction ratio.

[The independent NACA compressor image](https://ntrs.nasa.gov/api/citations/19930086451/downloads/19930086451.pdf#page=23)
offers a useful check on the first row. [compressor.py](compressor.py) fits
a projected ring of equally spaced tips to 16 visible blade corners, with
no image asset in the game. With 36 blades the residual is 2.2 pixels
per coordinate on a roughly 1,000-pixel diameter. Other counts can
also fit after changing perspective. The written source determines the
count. This photograph alone cannot.

The Python stage locks pressure orders to the flight model through its
reduction ratio. The intermediate drive contributes a low 40.625 Hz
resonance at flight idle and the compressor orders rise with shaft rpm.
[NASA's core source distinction](https://ntrs.nasa.gov/api/citations/20150010125/downloads/20150010125.pdf)
and [recent individual-source spectra](https://link.springer.com/article/10.1007/s13272-026-00962-2)
motivate a quiet high narrowband component in a wider intake band. A case
vibration supplies the lower shaft orders. The carrier, pressure gains and
casing shape are approximations, without engine-mounted microphone data.

Two-second exact-frequency projections at 7,800 rpm and forward aspect
gave −41.3, −59.6 and −70.2 dBFS at 130, 4,680 and 9,100 Hz. An eight-second
Hann-window spectrum at 4,000, 6,000, 7,800 and 8,000 rpm placed all three
maxima within one 0.125 Hz bin of their targets. A smoothing update too small
to advance a float now settles to the target, preventing a held governor
from remaining slightly off pitch. The stage measured 69.8 ns/frame total
under CPU contention. Earlier repeated wall-clock maxima reached 18.6 ms
despite block medians below 17 µs. Thread CPU and observed callback timing
are considered separately below.

## 9 · Twin exhausts

The [DGEN combustor investigation](https://ntrs.nasa.gov/api/citations/20180005229/downloads/20180005229.pdf)
motivates a broad, slowly fluctuating core under the mechanical noise.
The [mixing source scaling study](https://journals.sagepub.com/doi/10.1177/1475472X261452751)
and [subsonic jet spectra](https://www.sciencedirect.com/science/article/pii/S0997754615301047)
motivate a steep power response to velocity and a mixing peak that follows
exit speed divided by duct diameter. I used the [reported Python mass flow](https://en.wikipedia.org/wiki/Armstrong_Siddeley_Python#Specifications_(ASP.3))
as a first estimate, the shared propulsion model's residual thrust,
and the actual mesh outlet diameter of 376 mm. This neglects pressure
thrust and a separate exhaust temperature solution. A short thermal lag
and independent shear noise on both sides keep the roar from becoming
another tonal order.

At fixed 1,200 propeller rpm and 125 m/s, aft aspect RMS rose from −28.0
to −20.9 dBFS between flight idle and full power. Subtracting otherwise
identical front and rear aspect renders isolates the directional jet term.
Its spectral peak rose from 149 Hz at rest to 258 Hz at 125 m/s and
381 Hz at 250 m/s. Average CPU per sample pair reached 87.7 ns, about
0.42% of one core. Median and 99th-percentile 256-frame block wall times
were 22 and 506 µs. A 10 ms outlier on the shared machine exceeded a
5.33 ms block budget.
