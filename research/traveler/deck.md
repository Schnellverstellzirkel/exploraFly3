# Traveler under the coaming

The [pilot's video](https://youtu.be/SvJ_o_QdmI0?t=16) shows a modified
AA-5. The stacked electronic pair at 16.67 s sets the scale. Each bezel
measures 86.9 × 91.4 mm in the [G5 installation drawing](https://static.garmin.com/pumac/190-02072-01_12.pdf#page=33).
The [downward glance](https://youtu.be/SvJ_o_QdmI0?t=59) exposes the chart
mount, control shafts, switch bank, throttle and mixture. At 71.70 and
72.95 s the gauges shift against the curved lip. That parallax constrains
which faces sit proud of the rack. The [1972 cockpit photograph](https://aeroresourcesinc.com/uploads/197202-1972%20Grumman%20American%20AA-5%20Traveler.pdf#page=4)
and [owner's manual, figure 4](https://www.yankee-aviation.com/docs/AA5%20POH.pdf#page=7)
help with occluded controls. The 131 s upper-right crop shows the thin
bright folds on the vertical compass. The sliding canopy and wing tip
are particularly clear [near touchdown](https://youtu.be/SvJ_o_QdmI0?t=171).

## Geometry and light

The existing moving-eye survey supplies the lip, windshield and compass
stations. A raked metal rack returns into the sill, with physical recesses,
bezels, hardware, linked sliding yokes, lever travel and pedal wells. The
instrument faces are shaded on their own glass planes. A projected line
uses the difference of two edge coverages, following the pixel footprint
principle of [prefiltered lines](https://developer.nvidia.com/gpugems/gpugems2/part-iii-high-quality-rendering/chapter-22-fast-prefiltered-lines).
[Wu et al. 2025](https://cseweb.ucsd.edu/~ravir/liwenglint_sig.pdf) describe
why small specular features need a footprint. The compass glints here
come from rounded strips with actual silhouettes. The finishes approximate the sky and cabin
window reflections. All artwork is generated in instrument coordinates.

[Wang et al. 2026](https://research.nvidia.com/labs/rtr/publication/wang2026levelOfDetail/wang2026levelOfDetail.pdf)
show the temporal cost of switching geometry levels in sampled rendering.
For a nearby cockpit with little distance variation the simpler choice
is fixed geometry. Reject entire off-camera groups against the jittered
frustum, including their full control travel, and join adjacent submitted
ranges. All visible geometry competes with the ground in the same depth
buffer in both viewing modes.

[FAA data sheet A16EA, pp. 2 and 6](https://grumman.net/cgrcc/a16ea.pdf#page=2)
gives the 53.32 in chord and AA-5 limits of 30° down for the flaps and
15° up and 7.5° down for the ailerons. Use the
[section and rigging data](https://www.aucountry.com/ACA_Folder/Technical/Type_Cert/AA5x_Type.html)
for 3.5° incidence, 5° dihedral and 15% thickness. The rounded upper
ordinates, tip fairing, 80% hinge, 2.62 m split and cabin trim are estimates.

The [1975 handbook, p. 4-2](https://www.yankee-aviation.com/docs/AA5%20POH.pdf#page=1)
gives the operating arcs in calibrated mph and the tachometer green range of
2,200–2,700 rpm. [Figure 13](https://www.yankee-aviation.com/docs/AA5%20POH.pdf#page=11)
gives a 1 mph airspeed correction. The pointer and speed tape
show indicated knots, approximating calibrated speed by equivalent
airspeed. The correction fades below the tabulated range.

## Repeatable checks

```sh
make -f Makefile -f research/traveler/deck.mk build/deck build/deck-test build/survey-header build/traveler-timing
mkdir -p .cache/deck
build/deck-test
build/survey-header
build/deck .cache/deck 1920 1 2
build/deck .cache/deck 800 1 1
build/deck .cache/deck 1280 0
build/traveler-timing 1920 350 110 1
```

Relay the same look inputs through each revision's own game objects,
shaders, meter and optics. Mode 2 holds two views for native 1080p crops.
Mode 1 turns down and right from approach time 13 s, with a mouse step
at frame 3 of 30. The video starts at 59.53 s for this comparison.
Altitude, pose, light and timing differ. Both earlier builds show runway
through the lower rack. With the new geometry the panel displaces it
throughout the turn. Mean 8-bit luma at x 245–705 and y 285–389 in
frames 16–29 of the 800 × 450 clips was 168 in both earlier renders,
31 in this build and 47 in the recording. The recording has brighter
moving highlights on the dials and keys. These are descriptive crop
measurements, with no registration or target grade.

In the native 13 s forward view the change from 118a3ce is concentrated
on the compass edges and coaming shoulder. Outside the rightmost 337
columns and bottom 130 rows, the largest change in any channel was 6
out of 255.

GPU times in ms on a shared Radeon 780M with RADV, 1920 × 1080 glasses.
The forward run covers 110 frames starting at frame 350 after 96 warmup
frames. The last two columns measure only the cabin over 12 settled frames.

| Revision | Forward frame median | Forward cabin mean | Pilot median | Radios median |
| --- | ---: | ---: | ---: | ---: |
| 56196c0 | 4.904 | 0.268 | 0.478 | 0.626 |
| 118a3ce | 4.650 | 0.250 | 0.421 | 0.627 |
| Traveler | 4.726 | 0.282 | 1.039 | 1.333 |

The close view costs more to draw. Small full-frame differences are
within run-to-run variation. Independent ray tests found no openings
in 2,193 lower-cabin and 957 overhead samples.
All 930 recorded poses and 930 additional poses with varied offsets,
roll, pitch, aspect, jitter and 0.55× or 6× zoom passed independent
per-vertex clip checks. The recorded path submitted 56.2% of cabin
triangles in 3.96 draws per frame on average.

Replay has no recorded yoke or flap channel. Throttle is estimated from
shaft load and the speed tape assumes still air. The two display layouts,
airport diagram, course deviation, power and radio indications are
illustrative. This model omits switch interaction, occupants, the rear
cabin and the wing underside.
