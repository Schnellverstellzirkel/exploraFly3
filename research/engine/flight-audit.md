# Flight and footage audit

The control is `56196c0`. The candidate `118a3ce` includes the next six
changes to the environment, aircraft, camera and sound. Keep the two
domains separate when testing a change. Check physical surfaces in direct
view first. Then compare a moving lens to the real recording with the
same geometry and trajectory.

## Finding where the change occurred

Run `python3 research/engine/compare-scenes.py old new --capture OLD_TREE NEW_TREE`
with two built checkouts on the same GPU. The two output directories
can be reused for `python3 research/engine/compare-scenes.py old new`.
The tool needs NumPy and Pillow. No image registration or color correction
is performed. Errors measure change in encoded RGB code values. A large
difference identifies a patch to inspect. It does not imply a better or
worse result.

On RADV Phoenix at 1920 × 1080 with the stock pilot, the largest mean
absolute changes over any 128 × 128 patch were as follows.

| Shot | Whole image | Patch | Origin x, y | Observation |
| --- | ---: | ---: | --- | --- |
| bank | 2.57 | 40.40 | 1248, 616 | Additional exhaust across an existing plume |
| ice | 5.21 | 26.60 | 1291, 610 | The same effect on a shaded fuselage |
| geir | 2.25 | 24.95 | 95, 334 | Veil over far water and mountains |
| island | 2.12 | 7.99 | 387, 630 | New purple and green patches on the hillside |
| water | 1.04 | 7.08 | 941, 0 | New high-altitude streaks near the upper edge |
| river | 1.05 | 6.30 | 424, 161 | Cloud color and high haze |
| lens | 1.52 | 4.54 | 385, 135 | Low global change even with wearable optics |
| tex | 0.47 | 1.08 | 1772, 952 | Calibrated approach barely changes |

Several large defects predate the six changes. In both revisions the
route 7 valley has bright exposed material interrupting fields, route 2
has horizontal stripes across the lake and the direct cockpit view in
route 1 has indistinct instruments against a bright sky. A rollback of
the six changes would leave those problems in place.

## Cost

Build `make -f Makefile -f research/engine/lab.mk build/flight-cameras`.
For each checkout run `build/flight-cameras 1920 300 3 1` for Olden, then
replace the last argument with 2 for Geiranger. The probe flies through
960 ticks before 96 warmup frames per mode and times 300 more frames.
No desktop presentation, video encoding or extra CPU-side frame cap.
Here the GPU was an RTX 4060 Laptop on a shared machine. Order was ABBA
for Olden, BAAB for Geiranger. Values are the means of the two runs'
statistics. Clock, background activity and power sharing contribute to
variation. Recheck both before and after each optimization.

| Route and view | FPS before / after | Median GPU ms | p99 GPU ms |
| --- | --- | --- | --- |
| Olden chase | 219 / 205 | 4.19 / 4.50 | 7.09 / 7.73 |
| Olden cockpit | 223 / 212 | 4.10 / 4.32 | 7.24 / 7.62 |
| Olden wearable | 214 / 198 | 4.25 / 4.63 | 7.52 / 7.84 |
| Geiranger chase | 234 / 214 | 3.90 / 4.22 | 6.90 / 7.43 |
| Geiranger cockpit | 216 / 200 | 4.25 / 4.51 | 7.20 / 7.75 |
| Geiranger wearable | 209 / 191 | 4.38 / 4.75 | 7.43 / 8.13 |

In all six pairs the combined terrain and water pass and the mist pass
became more expensive. In the Olden wearable pair their combined average
increased by 0.265 ms. The resolve pass increased by 0.045 ms. These are
GPU stage averages, so do not sum them to predict a frame percentile.

## Independent references

Use the [real approach](https://youtu.be/SvJ_o_QdmI0?t=118) at 118–149 s
for camera response and geometry. Keep the 30 Hz sequence and record
static and temporal error separately as in [the approach study](../traveler/README.md).
For the terrain, [cliff surveys](../outcrop/README.md) measure shape
before appearance. [Forest sweeps](../forest/crossing.md) test the transition
between individual branches and entire stands. Respect the
[terrain and survey credits](../../assets/SOURCES.md).
