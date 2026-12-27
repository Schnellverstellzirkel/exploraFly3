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
The graphics shader and curve generator read the same blade dimensions.

## Reproduction

```sh
python3 research/traveler/loading.py --write
make -f Makefile -f research/traveler/lab.mk build/survey-load
build/survey-load
```

Fit at 12 interior points per interval, using 24 Gaussian nodes on each of
four radial pieces and 38 bisections. Test at 4,096 disjoint midpoints
with twice as many radial nodes. Each test uses density 1.225 kg/m³ and
the largest scale allowed by 100 m/s and 2,800 rpm for that ratio.

| Intervals | Peak speed error (m/s) | Thrust (N) | Power (W) |
|---:|---:|---:|---:|
|32|0.000904|0.561|63.92|
|64|0.000091|0.0561|7.14|
|128|0.000008|0.00526|0.633|

Use 64 intervals (1,040 bytes). The C++ probe checks 1,048,576 combinations
including rest, both axes and the change of torque sign. Dissipation
Qω − T(V+w) stays nonnegative. One run on a Ryzen 7 7840HS took about
12 ns per query including the check. At 2,020 rpm and 43.2 m/s, at
1.17 kg/m³, this yields 501 N. With the shaft stopped, drag is 246 N.
Across the 7,440 approach ticks the predicted steady power is 26.11–31.99 kW.
