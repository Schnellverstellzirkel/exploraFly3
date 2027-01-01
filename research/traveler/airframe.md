# Letting go of the Kerrville track

This is a game model of the 1975 AA-5 Traveler. The reconstruction measures
[body motion](trajectory.md) and [shaft rotation](rotor.md). It cannot tell
us the wind, pilot forces, gross weight or aerodynamic derivatives. Assume
still air, 800 kg and the existing fuselage datum for takeover. Copy the
instantaneous body, world velocity, body rates, phase, shaft speed and visible
controls. Set trim once from the dynamic pressure. The simulation has no
further access to the track. Reset solves lift, drag and shaft torque for a
level cruise, normally 115 mph with flaps up.

## Calibration

* [FAA A16EA revision 16, section I](https://www.macmak.com/flying/AA5B/Type_Cert_A16EA_Rev_16.pdf#page=1)
  gives the 150 hp O-320-E2G, 2700 rpm, 73-inch fixed-pitch propeller and
  control travels. Use the Traveler's 30° flaps and differential ailerons.
  The electric travel time of five seconds and hinge-force limit near
  manoeuvring speed are estimates.
* The [1975 owner's manual, section V](https://yankee-aviation.com/docs/AA5%20POH.pdf)
  gives gross-weight stall, climb and cruise data. The [specification sheet](https://data.ntsb.gov/Docket/Document/docBLOB?FileExtension=.PDF&FileName=Grumman+AA5+Owner%27s+Manual+%28Excerpts%29-Master.PDF&ID=40451952#page=2)
  assumes wheel fairings. The stall speeds constrain maximum lift coefficients
  to 1.599 clean and 1.827 with full flaps. Fit a parabolic drag polar and
  [propeller coefficients](https://web.mit.edu/16.unified/www/SPRING/propulsion/notes/node86.html)
  jointly against the climb and cruise tables. Use quadratic functions of
  shaft speed times diameter and axial velocity. This stays finite at rest.
  Blend to windmilling beyond the fitted range. The [optical blade fit](loading.md)
  absorbs only about 20 kW at 70 m/s and 2700 rpm at sea level. Retain its
  audio estimate at handoff and let the sound settle to the live load.
* Integrate [forces and moments](https://jsbsim-team.github.io/jsbsim-reference-manual/user/concepts/forces-and-moments/)
  at 240 Hz with an explicit midpoint and unit quaternions. Each half-wing
  sees its own speed and incidence, providing roll damping and adverse yaw.
  A separation state on each side relaxes over three chord transit times.
  [EuroGNC 2026](https://eurognc.ceas.org/archive/EuroGNC2026/pdf/CEAS-GNC-2026-080.pdf#page=6)
  distinguishes delay and relaxation using dedicated flight tests. The
  approach cannot identify both, so we model only relaxation. Use a scaled
  [representative light aircraft inertia tensor, table 15](https://ntrs.nasa.gov/api/citations/19720018355/downloads/19720018355.pdf#page=160).
  Tail derivatives, propeller wash coverage, crank inertia and separated
  flow are estimates. Deep stalls and overspeed are extrapolations. There
  is no structural damage. The [gear solver](gear.md) handles ground contact.

## CPU checks

```sh
make -f Makefile -f research/traveler/flight.mk build/traveler-flight-test
build/traveler-flight-test
```

With a 2200 lb load, hold the pose and velocity between ticks while the shaft
settles. Estimate climb from specific excess power. These are calibration
checks on the model, with no independent flight-test validation.

| Condition | Published | Model |
|---|---:|---:|
| Full throttle at rest | 2250–2375 rpm | 2309 rpm |
| Idle incidence sweep, clean / full flaps | 62 / 58 mph CAS at 1 g | 1.0006 / 1.0004 g at those speeds |
| Climb at sea level / 8500 ft | 660 / 280 ft/min | 661 / 286 ft/min |
| 8500 ft, 147 mph TAS | 2700 rpm, 75% power | 2691 rpm, 74% |
| Maximum level speed at sea level | 157 mph | about 154 mph |

All 7440 takeover ticks preserved the fitted starting state. Against the
starting tangent the first step differed by at most 40 µm and 13 µrad.
Three seconds hands-off from each of 930 recorded poses changed bank by at
most 2.28°, pitch by 5.14° including rollout and vertical speed by 1.42 m/s.
One run on a Ryzen 7 7840HS took 0.33 µs per tick including those checks.
The suite also exercises trimmed resets, control reversals, inverted starts
and zero airspeed. It passes AddressSanitizer and UndefinedBehaviorSanitizer.
