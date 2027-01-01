# Moving edges in the F4 recording

The [follow-up study](landing_edges.md) tests low-light detail,
H.264 delivery and two independent pilot recordings.

In the [Grumman approach](https://youtu.be/SvJ_o_QdmI0?t=118) the upper seal
rolls gently into daylight. The little metal rim has a much steeper rise,
a dark trough and a violet fringe. Increasing blur everywhere would widen
both edges. A larger video quantization step also made the simulated rim
less stable.

## Measurement

[Edge localization can bias measured resolution](https://library.imaging.org/ei/articles/38/8/IQSP-254).
[edge_motion.py](edge_motion.py) locates each edge independently in each
native 1080p30 film. Fit a straight line to the half-height crossings of
eleven adjacent scans with stable outer plateaus. Resample the central scan by
perpendicular distance from that line. Measure median profiles over ±8 px
in five regions with luminance and direction gates. The regions cover
upper and oblique seal, post, lining and inward-facing compass rim.
The fit supplies only the measurement axis. This is a natural-scene
diagnostic, sensitive to finish, defocus and compression.

Profile errors average absolute differences along each profile and then
give each region equal weight. The first number uses the reference step
height in studio Y′ codes. The other two give B′−Y′ and R′−Y′ excess in
full-range codes after [removing plateau colours](chromatic.md).
Use the six [fit times](../traveler/compare.py) as one-second windows.
Reserve the eight check windows on the same take for verification.

| Sample | Before | New |
|---|---:|---:|
| Fit, 180 frames | 4.65 / 4.93 / 4.96 | 3.50 / 4.41 / 4.21 |
| Check, 240 frames | 4.85 / 5.01 / 5.49 | 3.79 / 4.57 / 4.73 |
| All 930 frames | 4.76 / 4.74 / 4.87 | 3.67 / 4.20 / 4.16 |

| All frames | Pilot | 82d792c | 4f31527 |
|---|---:|---:|---:|
| Upper seal 20–80% rise, px | 2.55 | 2.16 | 2.33 |
| Seal overshoot | 9.6% | 15.5% | 12.7% |
| Rim 20–80% rise, px | 1.25 | 1.94 | 1.65 |
| Rim minimum relative to dark plateau | −17.4% | +2.8% | −8.1% |
| Variation along lining edge, Y′ SD | 1.89 | 1.08 | 1.16 |
| Variation along rim, Y′ SD | 3.22 | 5.75 | 6.34 |
| Profile change below 1 px/frame | 1.79% | 1.34% | 1.38% |
| Profile change at 3–9 px/frame | 2.32% | 1.66% | 1.72% |

Match neighbouring scans across consecutive frames with a slope correction.
Change is the median mean absolute Y′ profile difference relative to step
height. Faster edges in the video still show more variation. The median
change in plateau contrast there is one code versus half a code in both
renders. The post still lacks a distinct highlight. Near the end the
wires overlap the seal differently and the fasteners lack small highlights.
A stronger halo would also affect their surroundings.

## Optical model

[Mosleh et al.](https://arxiv.org/abs/2603.12493) model lens and sensor
degradations together. [Lu et al.](https://arxiv.org/abs/2511.12066)
distinguish colour misalignment from material colour. Here the
[lens](../../shaders/glasses.comp) redistributes light in the existing
sensor primaries. Shorten the lateral tail from 4.4 to 3.24 px at the
corner, increase its weight and attenuate it under motion and defocus.
A second redistribution transfers up to 7.92% red and 3.30% blue from the
near image to the 3 px guide, allowing axial colour. Every primary retains
unit weight on a uniform field. Even the strongest lateral fraction leaves
at least .15(1 − .84 × .452) − .16 × .452 > .020 of the original guide.

As in [ISP edge tuning](https://doc.sophgo.com/cvitek-develop-docs/master/docs_latest_release/CV180x_CV181x/en/01.software/ISP/ISP_Tuning_Guide/build/html/5_Module_Function.html),
[development](../../shaders/camera_delivery.glsl) treats the bright and
dark sides separately. Limit bright enhancement by channel headroom.
Recover dark detail only where both spatial scales agree and direct
light accounts for enough of the signal. Without that guard the dark
cowl joint lost about 13 codes in a short moving test.

Use [a 6,500-electron well at 1 µm](https://imagesensors.org/Past%20Workshops/2015%20Workshop/2015%20Papers/2-01_Venezia%20IISW%202015.pdf)
as a design point. Saturation near 2.1 exposed units gives shot variance
about .000322 times signal. Retain a fraction of that variance before
the response curve where the centre sample disagrees with the optical
integral. Flat fields and deep blacks receive none. One triangular
variate per address and 30 Hz readout approximates luma fluctuations.
This omits colour and row correlations. Neither lens coefficients nor
charge statistics are measured Meta hardware parameters.

## Controls and cost

At game seconds 13 / 24, native PNG profile Y′ errors were 7.84 / 7.89
on 56196c0, 7.89 / 7.86 on 118a3ce, 5.88 / 5.57 on 82d792c and
5.14 / 4.22 on 4f31527. Only the last pair isolates this change.
The last still's blue error increased from 6.52 to 6.83. Across the
full approach RGB MAE stayed at 7.971 and temporal Y′ MAE rose from
3.749 to 3.762. The rim can still show excess violet on a thin glint.

The unaided Kerrville and Olden captures were byte-identical across the
change. On 12-frame [Wyvern clips](delivery.md), gauge high-pass SD
was 3.13 → 3.14 in Olden and 3.64 → 3.64 in Geiranger. The
[control replay](readout.md) kept wing, panel and banking p90 epipolar
errors below one pixel. In the [GPU check](delivery_check.cpp) a 1/240 s
step kept the same readout. A 1/30 s step changed pixels at the edge
and left a flat patch unchanged. Neutral ramps retained zero reversals.

Alternating old, new, new, old at 1080p on a Radeon 780M gave mean
resolve times 2.104 → 2.121 ms in Kerrville and 2.162 → 2.176 ms in
Olden. Both differences fall within run variation. The camera reuses
the same textures, fetches and passes.

## Reproduce

Use the [local recording and export commands](chromatic.md) for both builds.
Run the measurement from the current revision. Use the same stock pilot.

```sh
python3 -m research.optics.edge_motion "$SOURCE" "$BEFORE" "$AFTER"
python3 -m research.optics.edge_motion "$SOURCE" "$PNG" --start 13 --count 1
make -f Makefile -f research/optics/quality.mk -f research/traveler/lab.mk \
    -f research/engine/lab.mk build/delivery-check build/traveler-timing build/flight-cameras
tools/validate build/delivery-check
build/traveler-timing 1920 390 120 1
build/flight-cameras 1920 90 2 1
```
