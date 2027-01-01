# Traveler touchdown and rollout

In the [pilot footage](https://youtu.be/SvJ_o_QdmI0?t=144), the runway
marks pass under the nose as the framing shifts vertically. A close crop
of the lower windshield at 144.3–147.3 s shows how much the hood moves in
the frame. It gives no direct observation of wheel loads. Use the
[930 fitted body poses and surveyed wheel stations](trajectory.md) to
estimate travel against the rendered ground and bridge decks. The two
main wheels first load at 26.775 and 27.979 s in the clip. Both clear
again after 28.53 s. The physics allows them to unload independently.

## Transferring control

The [series maintenance manual, chapter 32](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf)
describes the fiberglass mains, free caster and independent hydraulic
brakes. Start loaded wheels spinning at their local forward speed. Near
the surface the low speed in the flare overestimates the trim incidence.
Limit the initial pitch trim using the lift coefficient at the
[1975 manual's nominal approach speed](https://yankee-aviation.com/docs/AA5%20POH.pdf)
and gross weight. Apply this estimate only at handoff, fading out over
one chord of clearance. It preserves pose, rates and lever position.

The [2026 terminal manoeuvre study](https://www.mdpi.com/2076-3417/16/4/1686)
motivates checking asymmetric touchdown, wing clearance and rollout as
part of the same manoeuvre. As in [JSBSim](https://jsbsim-team.github.io/jsbsim/python/FGLGear.html),
use the velocity at each contact and resolve tyre forces in the local
surface plane. Following the [discrete compliant contact approach](https://drake.mit.edu/doxygen_cxx/group__mbp__discrete.html),
solve for impulses against the free-flight prediction. Six projected
iterations couple the three increasing-rate springs, velocity damping,
wheel inertia and brakes through the airframe. Longitudinal slip and
lateral scrub share a friction circle. A brake that can absorb the
remaining wheel momentum locks the wheel. The solved velocity change
contributes half a tick of displacement. No position snap is needed.

This is a game model. Stiffness, damping, dry friction, caster trail and
brake capacity are estimates. Reject excessive travel, sink and side
speed, steep steps and strikes at the propeller, wings, tail or cabin.
The rejection thresholds are gameplay choices. The model omits damage,
surface-specific friction, ground-effect aerodynamics and obstacles above
the queried surface. It samples a small set of moving points each tick.

## Checks

```sh
make -f Makefile -f research/traveler/flight.mk build/traveler-gear-test
build/traveler-gear-test
```

* All 7440 handoffs preserved the starting state. The first step differed
  from its tangent by at most 62.1 µm and 41.7 µrad. From 52 loaded keys,
  the first eight ticks differed from the next recorded body pose by
  4.39 mm and 0.102° in shaft direction at p95.
* All 930 keys survived three seconds hands-off. A separate ten-second
  full-forward input produced 643 latched crashes. The final 140 starts
  all stopped under braking. The same 140 climbed with full power. The
  minimum centre clearance after 11 s on power was 14.25 m. The parked
  aircraft moved at most 0.11 mm in 35 s on either road deck.
* On a level strip at 2200 lb the scripted inputs gave an 897 ft takeoff
  roll and 360 ft braking from 58 mph with full flaps. The [manual's
  figures](https://data.ntsb.gov/Docket/Document/docBLOB?FileExtension=.PDF&FileName=Grumman+AA5+Owner%27s+Manual+%28Excerpts%29-Master.PDF&ID=40451952#page=2)
  are 880 and 380 ft. Inputs and touchdown conditions affect both.
* On a Ryzen 7 7840HS the neutral trials cost about 3 µs per 240 Hz tick
  including site queries and checks. Braking trials averaged about 7 µs.
