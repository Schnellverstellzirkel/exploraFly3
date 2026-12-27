# Traveler engine recordings

```sh
make -f Makefile -f research/sound/lab.mk build/piston build/soundcost
build/piston pull | ffplay -f f32le -ar 48000 -ch_layout stereo -
build/soundcost traveler
python3 research/sound/assess.py build/piston --piston --rough
```

The same device-free synthesizer also runs in flight. No recordings are
sampled and there is no music or dialogue track. The test program writes
unaltered stereo floats at 48 kHz. See [listening.md](listening.md) for
dependencies and the interpretation of the psychoacoustic estimates.

## Moving parts

* The [AA-5 handbook](https://data.ntsb.gov/Docket/Document/docBLOB?FileExtension=.PDF&FileName=Grumman+AA5+Owner%27s+Manual+%28Excerpts%29-Master.PDF&ID=40451952#page=2)
  lists an O-320-E2G, 150 hp at 2,700 rpm, with a fixed-pitch propeller.
  [Lycoming's catalogue](https://www.lycoming.com/sites/default/files/attachments/O-320-E2G%2520Parts%2520Catalog%2520PC-203-7.pdf#page=11)
  specifies firing order 1,3,2,4. The
  [service manual](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=753)
  shows the four exhaust risers and one transverse silencer. Use
  [published dimensions](https://aeroresourcesinc.com/uploads/200208-1974-77%20Grumman%20American%20AA-5%2C5A%2C5B.pdf#page=6)
  for cabin width, wing area and span. Lift angles are game parameters.
* One 64-bit clock wraps every **two** turns. The high two bits index a
  combustion event. Two blade passages per turn coincide in frequency
  with four combustion events per cycle. The sum and difference between
  cylinder banks contribute other orders. Every induction and exhaust
  pulse inherits the energy of its own combustion event through the
  cycle. Fixed-point offsets give game estimates of valve timing.
  In the approach, the optically recovered shaft speed drives pitch,
  while [propeller torque](../traveler/loading.md) drives load. The
  visual pose seeds the clock once. The ambiguous blade index, installation
  angle and exact firing phase of the filmed engine are unknown.
* [Doerfler and Wyse](https://arxiv.org/abs/2603.09391) separate periodic
  excitations from inferred responses. We use explicitly finite, smooth,
  zero-integral pressure pulses with adjustable decay, superimposed on
  a stochastic source. Compute each shape once at startup. The mixture
  of pressure and mechanical radiation follows charge, temperature lag,
  changing blade load and small variations from one firing to the next.
* A common approach to [moving delay lines](https://link.springer.com/article/10.1186/s13636-024-00372-4)
  varies the read position. Here a cylinder change can cause an abrupt
  change in path length. Instead, put each **outgoing** pressure sample
  into the two nearest future slots at emission. All four pipes share
  one 256-float arrival buffer. This preserves pulse area and permits
  overlap without reading four histories. The longest path takes under
  114 samples. The common tailpipe has a separate, continuously varying
  return delay with a damped sign change. Riser lengths, speeds, body
  modes and radiation gains are estimates.
* The [NASA cabin experiment](https://ntrs.nasa.gov/api/citations/19790021786/downloads/19790021786.pdf#page=92)
  compares attached and isolated engines. Its six-cylinder installation
  shows separate blade and firing orders. It also shows how much energy
  is transmitted by the structure. A [Cessna 172 array study](https://hwtechnologies.com.au/pdf/ac_application_cessna1.pdf#page=2)
  found distinct paths near 1 kHz and at several kHz. The roof
  attachment of a high wing differs from this aircraft. Use the
  observations to check the spectral balance and keep the mounting
  vibration separate from the three airborne paths. No attempt is made
  to reproduce the cabin sound pressure level at a player's ear.

## Listening checks

The first pressure-only pass lacked the upper mechanical band. Adding
valve seating and more blade energy made the loudest 5 Hz dominate
(68% between 39 and 1,200 Hz at 2,020 rpm). Isolating induction,
propeller, exhaust, symmetric and antisymmetric mounts and airflow allowed
87 gain combinations to be compared on the same steady segment. Several
reduced roughness while increasing concentration. The final mix also
changed the excitation itself. Short, lightly randomized metal impacts
and stronger wake turbulence retain transients with less steady buzz.

|Condition|LUFS|Peak dBTP|Sharpness|Roughness|
|---|---:|---:|---:|---:|
|Initial 2,020 rpm|−30.37|−19.87|0.476|0.942|
|2,020 rpm, 43.2 m/s|−30.73|−19.89|0.759|0.582|
|2,650 rpm, 43.2 m/s|−23.83|−14.17|0.765|0.422|
|640 rpm, parked|−43.02|−29.23|0.784|0.268|

The 2,020 rpm concentration is about 41% over eight one-second windows.
At that same speed, raising commanded power from 26% to 72% in a
separate test raises sound level 4.4 dB. The psychoacoustic checks use
two seconds of the left signal at matched loudness. They are comparisons
of game builds. Listening remains necessary. The MoSQITo roughness
estimator can warn about a zero divisor in its subband modulation search.
The returned metrics above were finite. Before wheel synthesis the mixer
took 116 ns per stereo frame including timing on a Ryzen 7 7840HS.
All twelve Wyvern listening cases remained sample-identical.

## Ground contact

Evaluate the three tyre positions against the same surface the aircraft
sees. Keep each rim speed in m/s through loss of contact. The
[FAA spin-up discussion](https://www.faa.gov/documentLibrary/media/Advisory_Circular/AC_23-19A.pdf#page=54)
and [NASA touchdown model](https://ntrs.nasa.gov/api/citations/19960009449/downloads/19960009449.pdf#page=4)
motivate a tangential acceleration bound proportional to normal load
divided by wheel inertia over radius squared. Use estimated bounds of
358 and 262 m/s² per unit effective strut load, respectively, and cap
each increment at the current velocity error. Compression is in metres.
A new shot starts with the loaded wheels matching runway speed.

Excite separate mechanisms from positive loading rate, frictional work
and rolling speed. Loading is filtered and saturates at large impulses.
Sliding can produce [self-excited vibration](https://www.jstage.jst.go.jp/article/jsme1958/27/231/27_231_2016/_article/-char/en).
One bounded feedback term in the contact mode can overcome its damping
briefly while the rolling velocity catches up. Patch stiffness varies
continuously. Encounter rate with [road roughness](https://www.sciencedirect.com/science/article/pii/S0022460X08006317)
changes with speed. The coefficients are listening choices.
Vibration enters the floor through the loaded side, bypassing engine
propagation. Silent wheels skip all four per-sample filters.

Subtract the `offground` test from `flight` to isolate the gear. With
the measured runway and nominal aircraft geometry, the first nonzero
sample is at 26.775 s. The last response decays around 28.73 s. This
includes the [uncertainty in the inferred wheel heights](../traveler/trajectory.md).
The first rig could reach 2.23 times full scale on a sudden 90 mm stroke
on all three wheels. After bounding energy in the impact model, six
hard-landing, parked and repeated-contact cases peaked at 0.365 or below.
The automated check exercises a second contact, a jump to rest and
three wheels under repeated load. A fully loaded three-wheel test took
142 ns per stereo frame including timing, or 0.68% of one 7840HS core.

## Decaying filters

[Subnormal arithmetic](https://www.intel.com/content/www/us/en/docs/fortran-compiler/developer-guide-reference/2026-0/set-the-ftz-and-daz-flags.html)
shows up in long tails. On x86-64 enable flush-to-zero inside a render call
and restore the previous control and status register on exit. This keeps
the simulation and offline image processing in the caller's original
floating-point environment. After 100 blocks of 256 frames at 1,200 rpm
and 80% load, then 400 blocks of rest, 6,000 blocks of continued rest
took about 148 → 90 ns/frame in the Traveler and 109 → 88 ns/frame in
the Wyvern. Residual samples are below 2 × 10⁻³⁶ in magnitude. The twelve
Wyvern listening cases retained identical float samples.
