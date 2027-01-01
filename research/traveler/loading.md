# A fixed-pitch propeller as a load sensor

The [optical reconstruction](rotor.md) gives shaft speed, twist and a
nominal two-blade planform. The [body track](trajectory.md) gives forward
velocity independently of where the pilot looks. Together these constrain
the work absorbed by the propeller. A throttle position would require
further information about the engine, atmosphere, wind and rotational
inertia. These are **estimates for synthesis and simulation**, with no
airborne validation of thrust or power.

## One curve for the whole first quadrant

[QPROP](https://web.mit.edu/drela/Public/web/qprop/qprop_theory.pdf)
resolves local inflow and swirl. [AeroDyn](https://www.nrel.gov/wind/nwtc/assets/text/aerodyn.pdf#page=43)
discusses momentum coupling and the limits of section data in stall.
Our geometry and available observations justify a simpler forward model.
Integrate blade forces over radius using a smooth attached-flow polar
that tends to a plate at high angles. Blend the two **before** projecting
lift and drag. Solve for a uniform axial velocity increment w, matching
thrust from both blades to 2 ρ A w (V+w). Use the branch w ≥ −V/2.
Ignore swirl, radial induction, compressibility and Reynolds dependence.
The reference pitch is one of the
[certificated AA-5 options](https://www.macmak.com/flying/AA5B/Type_Cert_A16EA_Rev_16.pdf#page=1).
The camber and drag assumptions introduce much larger uncertainty than
the fit errors below. The model covers forward flight and windmilling.
Reverse flow and reverse shaft rotation are clamped at zero.

At fixed pitch the equations are homogeneous in velocity. Choose
S = V + ωR and u = V/S. The entire operating range including a parked
aircraft and a stopped propeller fits on [0,1]. Handle rest separately.
Fit w/S and Q/(ρAR S²) where Q is shaft torque. Recover thrust from
momentum, so there is no independent thrust fit to drift away from inflow.
The runtime cost is two adjacent 16-byte reads and shared cubic weights.
Jointly fit all values and tangents with a continuous first derivative.
This avoids fitting noisy derivatives near the transition through stall.
The graphics shader and curve generator read the same [measured blade
dimensions](rotor.md). The shader uses the projected width looking along
the shaft. Divide this by the cosine of the local pitch angle to recover
the section area for the load integral. This distinction matters most
near the spinner.

## Reproduction

```sh
python3 research/traveler/loading.py --write
PYTHONPATH=. python3 research/traveler/planform.py
make -f Makefile -f research/traveler/lab.mk -f research/traveler/flight.mk \
    build/survey-load build/traveler-flight-test build/traveler-gear-test build/traveler-run-test
build/survey-load
build/traveler-flight-test
build/traveler-gear-test
build/traveler-run-test
```

Fit at 12 interior points per interval, using 24 Gaussian nodes on each of
four radial pieces and 38 bisections. Test at 4,096 disjoint midpoints
with twice as many radial nodes. Each test uses density 1.225 kg/m³ and
the largest scale allowed by 100 m/s and 2,800 rpm for that ratio.

| Intervals | Peak speed error (m/s) | Thrust (N) | Power (W) |
|---:|---:|---:|---:|
|32|0.001088|0.333|38.89|
|64|0.000105|0.0318|3.67|
|128|0.000010|0.00306|0.325|

Use 64 intervals (1,040 bytes). The C++ probe checks 1,048,576 combinations
including rest, both axes and the change of torque sign. Dissipation
Qω − T(V+w) stays nonnegative. One run on a Ryzen 7 7840HS took about
14 ns per query including the check. Across 7,440 tracked samples,
steady power varies from 21.62 to 31.05 kW.

## Independent checks

The [dimensional calculation](planform.py) integrates forces by adaptive
Gauss–Kronrod quadrature and solves the momentum balance with Brent's
method. It shares the dimensions and the assumed section polar. It uses
neither the fitted knots nor the generator's fixed quadrature. Test
density is 1.17 kg/m³. The two positive thrust checks retain a .1 N
tolerance on the runtime table.

The [two-arm measurement](rotor.md) changed the projected taper
from 57.6 to 63 mm. Regenerate all 65 knots using the same twist,
inner shank, tip, section polar and station count.

| Shaft and axial speed | Original, N | 57.6 mm, N | 63 mm integral, N | 63 mm table, N |
| --- | ---: | ---: | ---: | ---: |
| 2300 rpm, static | 1693.41 | 1908.87 | 1857.183 | 1857.19 |
| 2020 rpm, 43.2 m/s | 501.35 | 460.03 | 449.260 | 449.26 |
| Stopped, 43.2 m/s | −245.88 | −273.53 | −270.627 | −270.63 |

These numbers check the implementation against the model. The first
two results would be 1722.98 and 432.33 N with the revised geometry
and the projected chord left uncorrected. The [live flight fit](airframe.md)
uses a separate empirical thrust and torque curve, giving about 2585 N
static at 2300 rpm under the same density. Its difference from the
section model is substantial. The load table estimates recorded
throttle, induced speed and sound at handoff. Shaft phase, angular speed,
inertia and pilot controls retain the flight model's definitions.

With the revised table full throttle at rest reached 2309 rpm. The
[AA-5 type certificate](https://gpa.grumman-parts.com/wp-content/uploads/2014/04/A16EA.pdf#page=1)
gives 2250–2375 rpm for the 7359 combination. The [ground runs](gear.md)
gave 897 ft takeoff roll and 360 ft braking, compared with 880 and
380 ft in the [1975 model data](https://www.aya.org/AA-5-Traveler).
These are gross simulation checks. They do not measure installed thrust.
All 930 neutral takeovers passed, as did sound continuity, 24/511 Hz
preview and impact recovery. Maximum first-tick departure from the
shaft tangent was 116 µrad, up from 107 µrad with the wider tip.
