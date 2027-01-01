# The propeller in the engine cover

Inspect native frames 269–271 around (706, 843), 794 × 175 pixels, and
839–841 around (660, 925), 794 × 155 pixels. In the [pilot footage](https://youtu.be/SvJ_o_QdmI0?t=146)
the pale vertical reflection and blue diagonal shadow separate on
rollout. They also merge, particularly to port. The old paint lost too
little light where they met. On the right shoulder the crossing often
arrived at the wrong place. The tests keep the measured [sun](sunlight.md),
propeller, readout, view and windscreen fixed.

## Where the light hits

Use the [previous cowl experiment](cowl.md) with a denser survey of the
actual mesh at `38dbea2`. Measure 2,199 front-facing triangle centres,
including the shoulders. Keep those bearings for every comparison.
The [probe](enamel.py) uses the normals and the moving eye to distinguish
a reflection from a direct shadow. For a depth scan, use only training
observations with mirror coverage below .08 and centres 325–725 mm aft
of the disc. Use the same positive-pulse test and 10 mm steps as before.

At 250–350 mm starboard of the shaft, the median shift in forward
depth along the measured bearing is −90 mm at 116 pilot probes. The
interquartile range is −120 to −70 mm. The original render gives 0 mm
at 110 probes, with quartiles −10 and +10 mm. Because the eye sees the
surface almost edge-on, a small rise in the door moves the intersection
a long way along a ray. Transform the shifted points into the aircraft
frame and compare their heights to the two-section crown. The middle of
this shoulder needs about 3–4 mm more height.

Simply adding a 4.4 mm bend moves the visible tangent up by about one
pixel near the starboard edge. Measure the strongest four-pixel change
in Y′ along each contour normal, using the same poses. Jointly lower the
front section by up to 1.8 mm and bow the door up to 5.2 mm between
the effective supports. The [mesh](../../engine/traveler.cpp) uses the
existing cross-section spline and a quartic with zero slope at both
ends. No extra triangles. The repeat depth scan on this render gives
−90 mm at 113 probes, with quartiles −120 and −70 mm. These are effective
dimensions in the fitted cabin coordinates. The mechanical attachment
points remain uncertain.

## Where the energy goes

The [OpenPBR layering discussion](https://blog.selfshadow.com/publications/s2025-shading-course/openpbr/s2025_pbs_openpbr_notes_v1.3.pdf#page=9)
describes weighting the substrate by directional coat reflectance.
[Wang et al.](https://www.cvlibs.net/publications/Wang2025SIGGRAPH.pdf#page=6)
separate specular visibility and the mirror direction from the other
light transport terms. Our [paint model](../../shaders/traveler.frag)
uses a small fitted approximation. Move a fraction of diffuse fill
into the broad reflection at grazing angles. Before weathering and
occlusion that transfer leaves their sum unchanged. The field and
upper sky now have separate returns. Fit the pigment, sky gain,
finite glint and narrow sky component against direct sun, blade
shadow and oblique sky directions in training seconds.

Let S and M be the fractions blocked on the solar and mirror rays.
Both use the same [moving blade](../../shaders/blade.glsl) and scan,
with spreads .0093 and .054 radians. A narrow reflection trades sky
for the dark blade back in proportion to M. For the broader sunward
component use max(0, S + M − 1), a lower bound on simultaneous coverage.
When one blade spans both rays it often obscures the bright directions
between them, too. This is a proxy for angular integration. It can miss
partial overlap and makes no distinction between two opposite blades.
Cap the two losses together at the available reflection above the blade
return in each channel. Assigning the entire reflection to M alone
over-darkened single strokes and raised held pulse MAE from 3.40 to 3.67.
The model uses no additional rotor query, mask, texture or trajectory data.

## Results

Compare the original with `35ad9a8` and `45f45e1` together. A pulse
is the mean of the adjacent Y′ samples minus the current one. Keep
the [same visibility and brightness criteria](sunlight.py) as in
the first experiment. Withhold the middle second of every group of
three and exclude pulses that cross a second boundary.

| Probe observations | Count | Pulse MAE before → after | Correlation before → after |
| --- | ---: | ---: | ---: |
| All | 1,218,329 | 3.35 → 3.02 | .722 → .814 |
| First 10 seconds | 406,146 | 3.04 → 2.90 | .771 → .816 |
| 10 to 19 seconds | 413,413 | 3.88 → 3.33 | .702 → .815 |
| Last 12 seconds | 398,770 | 3.11 → 2.81 | .688 → .809 |
| Held | 395,500 | 3.40 → 3.03 | .723 → .820 |
| Held port | 193,810 | 3.03 → 2.57 | .815 → .878 |
| Held centre | 111,277 | 2.84 → 2.88 | .773 → .802 |
| Held starboard | 90,413 | 4.88 → 4.19 | .564 → .687 |

The 4,424 held observations with S above .88 and M above .82 give
mean pulses of 54.83 in the pilot capture and 30.33 → 51.72 in the
renderer. Pulse MAE there falls from 25.47 to 10.10. On held isolated
reflections, M above .88 and S below .06, the mean is 2.98 in the
capture and .57 → 2.42 in the renderer. The late direct shadow still
looks too grey. Over the first ten seconds, ordinary Y′ MAE on these
bearings rises from 5.46 to 5.51. The tests share one recording and
we compared several alternatives on this split.

On the [fixed historical mask](cowl.md#repeating-the-checks), cowl RGB
MAE falls from 9.450 to 9.054 across 71,405,408 pixels and from 9.327
to 8.904 on held frames. The share within 16 codes on every channel
rises from 81.87% to 83.90%. Across the full 930 frames the whole-image
RGB MAE changes from 7.625 to 7.609 and temporal Y′ from 3.707 to 3.701.
These results measure pixel agreement.

## Repeating the checks

Use a local 1920 × 1080 limited-range BT.709 pilot movie and two 31 s
F4 exports at 30 Hz. Build the baseline probe against the earlier loft
so both renders use the same bearings. The default receiver output
retains its four columns after the shaft header.

```sh
make -f Makefile -f research/traveler/deck.mk -f research/traveler/loft_normals.mk \
    -f research/traveler/seat.mk build/deck build/deck-test build/survey-header \
    build/traveler-loft-test build/survey-receivers build/traveler-seat-test build/traveler-timing
git show 38dbea2:engine/traveler.cpp > build/nose58.cpp
c++ -std=c++20 -ffp-contract=off -O3 -Iengine -isystem .deps/usr/include \
    -isystem .deps/usr/include/x86_64-linux-gnu build/nose58.cpp \
    research/traveler/receivers.cpp -lzstd -o build/probe58
python3 -m research.traveler.enamel pilot.mp4 before.mp4 after.mp4 --probe build/probe58 --scan
build/traveler-loft-test
build/deck-test
build/survey-header
build/traveler-seat-test
mkdir -p build/clean build/glasses
build/deck build/clean 1280 0 3
build/deck build/glasses 1280 1 3
build/traveler-timing 1920 410 96 0
build/traveler-timing 1920 410 96 1
```

All 3,696 cowl triangles have outward normals. The minimum dot product
with the face is .997. The off-axis checks use displaced eyes and turn
the aircraft relative to the same sun. Two interleaved timing runs per
mode on a Radeon 780M gave mean cabin costs of .347 → .359 ms clean
and .332 → .349 ms with glasses. Individual total frame medians ranged
from 3.71–3.85 → 3.69–3.94 ms clean and 4.72–4.95 → 4.96–5.04 ms with
glasses. Other stages varied between runs.

## Light near the skyline

After the [windshield roll](foot.md) change, the mirror reflection in
the engine paint still carried too much contrast across the low
skyline. A rough top layer averages incident light as in the
[OpenPBR layering model](https://blog.selfshadow.com/publications/s2025-shading-course/openpbr/s2025_pbs_openpbr_notes_v1.3.pdf#page=9).
Clip a cone of slopes at the representative skyline, about 1.4 degrees
up. Evaluate the airfield sky along its visible mean direction and use
a low ground return for the remainder. The cone's .060 slope spread
already includes most of the fine enamel relief. Retain the coherent
normal variation on the mirror ray at a reduced amplitude. The field
and skyline are approximations, especially in banked flight.

Repeat the enamel command above with `build/survey-receivers` from
`8f30ae4` and the moved-roll export as control. On 382,000 held samples,
Y′ MAE changes from 5.570 to 5.230. Pulse MAE falls from 3.033 to 3.011
and correlation rises from .820 to .826. Direct-shadow pulse MAE falls
from 10.083 to 9.599, overlap from 9.986 to 9.177. Isolated mirror
pulses get worse, 4.477 to 4.634. With fixed [cowl labels](gaps.md)
the held paint RGB MAE falls from 6.222 to 5.747 and temporal Y′ from
3.407 to 3.384. Across all frames the corresponding RGB MAE is
6.383 → 5.873, with a regression at 6–13 seconds, 5.303 → 5.402.

The displaced-eye, turned-aircraft checks above remained continuous.
Over interleaved 96-frame runs the mean cabin times were .407 → .426 ms
clean and .366 → .362 ms with glasses. The total GPU medians averaged
4.161 → 4.347 ms and 5.062 → 4.954 ms. These measurements share the
same recording, pose calibration and hardware. Small differences in
timing are within run-to-run variation.
