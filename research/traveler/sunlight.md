# Locating the Kerrville sun from the turning propeller

In [the pilot's arrival](https://youtu.be/SvJ_o_QdmI0?t=118) at 1080p30, the
two blades can line up with the simulation while their shadows miss.
Compare four consecutive frames at 131.03 s, from (987,864) over 390 × 173
pixels, then at 136.50 s from (1100,865) over 360 × 198. In the first
sequence the low sun throws an extra dark streak across the enamel. In
the second the pilot's blade tip reaches inside the windshield, over the
carpet on top of the instruments. The earlier renderer had no crossing
there. The two surfaces have very different reflectances.

## Using the motion

[Du et al.](https://arxiv.org/abs/2612.39461) isolate shadow variation on
surfaces of fixed albedo when the sun moves. Here the sun is nearly still
while the occluder turns. Use the actual [mesh](receivers.cpp) and the
[measured shutter and shaft](rotor.md). Project the same barycentric
surface samples into every frame, excluding the publisher's graphics.
Apply the rolling readout displacement using that point's projection in
the previous frame. Keep the unshifted ray for the shaft phase.
Measure a pulse as the mean of the neighbouring frames' native Y′ at
that point minus the current Y′. Skip both ends of each second so these
three observations stay wholly inside one group. Hold out the middle
second of each three-second group, starting at source second 119.

[The solve](sunlight.py) intersects each light ray with the rotor disc in
the instantaneous cabin basis. Compare the projected, pitched chord to
the transverse offset from the swept centreline. The 20 mm footprint and
25 mm radial transition allow for survey uncertainty. Eliminate a linear
contrast scale on each receiver by minimizing normalized squared error
over positive pulses, including zero response away from the beam. Weight
the two errors by their counts of pulses stronger than 20 codes. Search
a grid of directions and locally refine its minimum. Neither receiver
needs to identify which of the two opposed blades made the shadow.

The training estimate in runway coordinates is (−.340, .90, .381).
Azimuth is relative to the strip, negative to the left. The early,
middle and late thirds separately give −21.5°, −20.3°, −21.2° and
elevations 24.9°, 21.3°, 21.6°. Use the nearby joint estimate
(−.34, .90, .39) from the first loft samples. Elevation changes from
9.2° to 22.1°. A fit to the enamel alone suggested about 26°. At that
elevation almost all rays from the carpet pass beyond the tip.
An independent check on the small utility shed near (62, −111) was
inconclusive. Its shadow crosses a fence and a dark strip of ground.
The small runway lamps are useful for inspecting shadow direction from
other angles. They cannot resolve a reliable length in this recording.

## Shared rendering

One direction feeds the [field shadow maps](sun.md), the blades, the
glass and all the exterior lighting. The camera, exposure and shaft
timing are unchanged. The coaming and cowling keep their diffuse fill
under the moving shadow. The field uses the same finite solar image
integral as the other aircraft. The beam divided by π now multiplies
ordinary diffuse ground incidence, matching the old horizontal
irradiance while going to zero at grazing angles. The [cut grass
layer](field_light.md) intercepts more of that beam. Its first scatter
and dry litter return were rebalanced. The [pavement](pavement.md) and
[windshield](screen.md) contributions were calibrated with this light.

To transfer the empirical daylight model, sample sky and
[finite-path air](field_light.md) by solar separation and elevation.
Fit nonnegative coefficients at the new incidence over a range of
directions, then check through the aperture. A separate narrow red
aerosol lobe made distant ridges look pink through the port pane.
One shared phase with different layer colours works better. The model
describes one clear sky. Its colours away from the recorded view lack
photometric calibration.

## Delivered motion

Compare the local 31 s export of `3efbf02` with that base plus the
joint light, adjusted glass and a pre-final paired pavement fit.
These figures include the material changes. Use the original pilot
coordinates for both movies. Holdout samples are correlated within
each frame and the fit depends on an existing camera and shaft solve
from this same flight.

| Surface | Samples | Y′ MAE | Pulse MAE | Signed pulse correlation | Events recovered |
| --- | ---: | ---: | ---: | ---: | ---: |
| Cowling | 206,348 | 8.52 → 4.78 | 9.28 → 2.80 | .158 → .677 | 38.0 → 76.1% |
| Felt | 115,471 | 13.55 → 12.70 | 4.02 → 3.52 | .013 → .536 | 1.2 → 49.4% |

Of 6,267 pilot enamel pulses and 2,050 felt pulses over 20 codes,
count a recovery when the same engine sample darkens by over 15.
Over all 930 frames RGB MAE changed from 9.725 to 9.654, PSNR from
23.62 to 23.75 dB and temporal Y error from 4.295 to 4.059.
Pixels within 16 codes on every channel fell from 79.39 to 79.23%.
In eight held-out 8-draw stills, sampling every fourth row and column
of the previous field masks, the sky improved (6.15 → 5.69 RGB MAE)
and grass at 50–200 m regressed (7.71 → 8.37). The whole movie score
does not measure immersion or validate a different flight.

On a Radeon 780M, the median of three interleaved 96-frame medians
after 96 warm-up draws was 4.916 → 4.956 ms. A single clean-view pair
gave 3.772 → 3.763 ms. Both differences fit the observed timing scatter.
The rotated atlas grew from 2,598 to 3,261 pages (4080 × 2992 to
4080 × 3740), while clipped triangle references fell from 275,698 to
178,235. All 1,118,208 comparisons of duplicated atlas texels agreed.

## Reproduce

Run from the repository root with a local 1920 × 1080 limited-range
BT.709 pilot movie and an earlier 31 s export. Build and render each
revision with its matching data and shaders. Later material edits will
change the measured errors.

```sh
make -f Makefile -f research/traveler/lab.mk build/fly build/traveler-probe \
    build/traveler-timing build/survey-light build/survey-receivers
build/fly --airfield --glasses --start 0 --seconds 31 --fps 30 --mute \
    --size 1920x1080 --film revised.mp4
OPENBLAS_NUM_THREADS=1 python3 -m research.traveler.sunlight pilot.mp4 earlier.mp4 revised.mp4
python3 research/traveler/compare.py pilot.mp4 revised.mp4
tools/validate build/survey-light
build/traveler-timing 1920 390 96 1
build/traveler-probe sky.png 13 8 1280 0 1 0 -220 4 -24 17 58
build/traveler-probe lamps.png 13 8 1280 0 1 -34 306 4 22 -21 38
```

## Matching the changing shutter

For the [metered shutter and updated blade](rotor.md), use a timing
log from the build that rendered the comparison. The shadow fit and
the `enamel` and `cowl` surveys accept the same optional `--meter` file.
Without it, the probes retain the original 310 µs integration.

```sh
build/traveler-timing 1920 0 930 1 --meter > build/exposure.txt
OPENBLAS_NUM_THREADS=1 python3 -m research.traveler.sunlight pilot.mp4 revised.mp4 \
    --meter build/exposure.txt
python3 -m research.traveler.enamel pilot.mp4 revised.mp4 \
    --probe build/survey-receivers --meter build/exposure.txt
```

At `f5747b5` the 930 readings span 245–414 µs. The fitted light on the
pilot movie changes from −21.02° azimuth and +23.50° elevation with
fixed integration to −21.03° and +23.48° with these readings. The
early, middle and late thirds give +24.50°, +23.05° and +22.63°.

Check for bias by fitting the same model to the render, where the
incident light is known.

```python
from research.traveler import sunlight

survey = sunlight.Survey("build/survey-receivers", meter="build/exposure.txt")
y = survey.sample("revised.mp4", 0)
t, j, held = sunlight.samples(survey, y)
dark = sunlight.pulse(y)[t, j]
print(sunlight.fit(survey, t[~held], j[~held], dark[~held]))
```

This returns (−.3419, .90, .3967), or −20.80° and +22.39° for a
known −20.70° and +22.07°. Direct shade and the blade reflection
can overlap, which the single-direction fit cannot separate. On
382,000 held [enamel samples](enamel.md) the pulse MAE is 3.019 Y′
with correlation .824. It reaches 9.353 Y′ at the 4,325 predicted
overlaps. The shutter effect on the solve is small compared with the
variation across the flight. Keep the existing sun direction.
