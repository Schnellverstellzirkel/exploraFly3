# Preserving engineered grades

A few longitudinal heights keep the pavement smooth but change its
appearance from the cockpit. On Runway 12 the laser survey shows a
persistent drop towards the right. On Runway 03 the sign changes.
At a camera height of two metres the difference across the width of
the main runway is about 15% of the eye height.

## Survey

[Cross-section extraction from lidar](https://www.sciencedirect.com/science/article/abs/pii/S0263224124002537)
and [Oregon DOT's mobile survey study](https://www.oregon.gov/odot/Programs/ResearchDocuments/SPR866_PrototypingAutomatedFrameworkForMobileLidarData.pdf#page=90)
address the difficulty of determining cross-slope from individual profiles.
The game has an airborne survey, no wheel trace, and two nearly straight
pavements with [published end points](https://www.airnav.com/airport/KERV).
Convert those to the [site frame](kerdata.py). Measure every 1 m
ground cell whose centre is inside the pavement, leaving a metre at the
verge. Use a single robust solve over the entire strip.

[grade.py](grade.py) fits two cubic splines simultaneously. The first
describes elevation along the centreline. The second scales the signed
distance across the section. Penalize their second differences, with
stronger regularization for the crossfall. With controls every 15 m, this
avoids abruptly changing slope at a section boundary. Feather to the
surrounding lidar outside the shoulders. The two surfaces enter the
regular elevation atlas before quantization, so collision queries,
shading, occlusion and shadows share the result.

Withhold the first 16 m in each 85 m block. Absolute errors against
withheld ground-grid heights in millimetres are shown below.

| Strip | Samples | Centreline median / p90 | With crossfall | Also fit curvature across the strip |
| --- | ---: | ---: | ---: | ---: |
| 12/30 | 9,856 | 69.29 / 130.18 | 10.41 / 25.73 | 10.08 / 25.24 |
| 03/21 | 3,263 | 37.57 / 73.76 | 10.15 / 25.80 | 10.04 / 25.66 |

The two-coefficient fit captures most of the improvement. The final fits
use all 51,212 and 17,179 cells, respectively. Their median transverse
slopes are −0.990% and +0.934%. Spatial holdout measures agreement with
the filtered survey. Calibration, measurement noise and work done since
the 2018 flight limit absolute accuracy.

## Runtime

The [height mesh](../../engine/height_mesh.cpp) accepts a per-corridor
error budget. Add a grid diagonal around the footprint and propagate
the tightest constraint from both children before charging the parent's
height error. A nonzero tolerance permits adaptive subdivision. A zero
tolerance keeps every sample on a hard contact such as a bridge joint.
For rendering, the [projected error bound](views.md) still applies to
any further simplification of the resulting mesh.

```sh
python3 research/traveler/grade.py "$scratch/all" --layout shaders/airfield_layout.inc
make -f Makefile -f research/traveler/lab.mk build/survey-surface build/survey-progressive
for epsilon in .025 .075 .45; do build/survey-surface "$epsilon"; done
build/survey-progressive
```

With a 3 mm corridor budget, all three terrain tolerances give the same
largest absolute differences against the 2.5 m filtered grid. Across
27,435 probes on the main runway and 16,425 on the second they are 1.71
and 1.92 mm. Uniform 75 mm simplification gave 5.43 and 21.73 mm.
Pinning every sample reduced those deviations to 0.84 and 1.16 mm but
increased packed geometry from 38,322,780 to 38,631,100 bytes and
average submitted triangles from 566,656 to 583,317 at the 0.32 px
budget on the original 930-pose track.

This is a simulation asset and unsuitable for navigation.
