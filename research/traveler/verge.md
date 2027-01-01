# Grass at the edge of the runway

The [pilot's video](https://youtu.be/SvJ_o_QdmI0?t=118) shows a dark
contact and a wider straw-coloured band at the transition into grass.
The earlier simulation had a pale thin line. Although its base colour
changed, the surface still scattered light through grass and picked up
some of the taxiway highlight.

## Estimating the transition

Use the [local terrain](aggregate.py) and measured rays to assign the
centres of 4 × 4 pixel cells a distance from the edge. Restrict the
[land and strip labels](gaps.md) to within 250 m of the eye and the first
1,250 m of Runway 12. Use native captures from seconds 6–14 and frames
185, 223, 277, 317, 348, 393, 438, 497, 551, 603, 683, 748, 816 and 923.
These are approximate coordinates. Small shifts in attitude, terrain and
readout can move cells between bins, especially at the far end.

| Metres outside pavement | Pilot Y′ | Previous | Graded |
| --- | ---: | ---: | ---: |
| Left 0–0.25 | 163.5 | 177.0 | 169.3 |
| Left 1–1.5 | 170.3 | 174.6 | 173.7 |
| Right 0–0.25 | 137.3 | 149.5 | 134.0 |
| Right 1–1.5 | 146.5 | 147.9 | 147.5 |

Model compacted earth at the contact, with drying stems mixed into
the outer verge. Reduce both the leaf layer and the specular binder by
the exposed soil fraction. The [surface survey](surfacing.md) keeps the
transition off continuous pavement. Fade the detail on unresolved
footprints. Retaining it along the narrow axis alone slightly increased
the error in moving views. Both strips and both directions share the
same rough, irregular contact.

## Directional response

In 372,069 sunlit cut-grass cells on the first fifteen integer seconds
the green and blue channels in an initial soil trial averaged 1.33 and 2.19 levels
above the pilot's. On the left this grew to 3.82 and 6.69. Adjust the
[standing and flattened leaves](plantings.md#short-and-upright-leaves)
separately. The upright stems occur only on managed ground. Reduce
transmission towards the light, especially in blue, and raise reflected
green. Keep the reduced diffuse return of exposed dry litter. The
directional response follows [leaf inclination](https://turf.umn.edu/light-reflection-and-mowing-patterns)
and separate leaf reflection, transmission and soil terms as in
[PROSAIL](https://joss.theoj.org/papers/10.21105/joss.10451).
The coefficients are estimates in the renderer's daylight units.
These images alone cannot separate leaf optics from atmospheric and
windscreen scattering.

Run `python3 research/traveler/verge.py` for a check on the direct
return. Integrate over outgoing directions with cosine weighting and
divide by the incident beam at the field sun elevation. For a uniform
cut patch at maximum survey brightness and five vegetation activities,
the largest RGB fractions were 0.483, 0.700 and 0.306. Changing from
32 × 32 to 64 × 64 Gauss–Legendre nodes changes each by under 0.000004.
The check assumes level ground and no lean, variation or clumps.

## Moving comparison

Use the [same definitions](surfacing.md#native-comparison) over the
31 second exports with a fixed atmosphere, lens and airframe. The
earlier values include the road material revision. The 390-frame
subset is the team's usual split. Some of its stills were inspected
above, so the subset is a diagnostic on the same arrival.

| Support | RGB absolute error | Temporal Y′ error |
| --- | ---: | ---: |
| 930 frames | 6.7002 → 6.6698 | 3.1191 → 3.1151 |
| Land | 8.6344 → 8.5031 | 4.0427 → 4.0440 |
| Runway | 5.9046 → 5.7715 | 3.8912 → 3.8611 |
| 390-frame subset | 6.3276 → 6.2887 | 3.1539 → 3.1489 |
| Subset land | 7.5079 → 7.3364 | 3.5849 → 3.5931 |

The runway label includes the edge. The paved surface shader is
unchanged. Land contrast within 4 × 4 cells rose from 2.055 to 2.075
against 2.825 in the recording. The motion error on land increased
slightly, particularly late in the rollout. From frame 500 on, land
RGB improved from 7.49 to 7.27 while temporal error rose from 3.22 to
3.30. The land here has much more contrast than before, still below
the pilot's. No attempt was made to synchronize individual tufts.

At 1920 × 1080 on the Radeon 780M the mean airport pass measured
3.578 ms in both exports. GPU frame median including readback was
12.138 and 12.339 ms, p99 16.063 and 15.794 ms. The shader requires
no new resources.
