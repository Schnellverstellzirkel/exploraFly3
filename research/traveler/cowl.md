# Reading the Traveler's engine cover from a moving shadow

At [136.9 seconds in the pilot movie](https://youtu.be/SvJ_o_QdmI0?t=136)
inspect the 835 × 130 crop from (825, 785) across three native frames.
A dark stroke sweeps down the right shoulder and changes shape as the
blade turns. A narrow bright strip stays at the windshield foot. The
previous mesh also put a bright stripe along its leading boundary.
On a smooth nose bowl the visible tangent moves with the eye.

The [follow-up survey](enamel.md) measures the outer shoulders and
the shared loss of light where the two moving strokes meet.

## Evidence for the shape

The [1975 AA-5 three-view](https://commons.wikimedia.org/wiki/File:Grumman_American_AA-5_Traveler_3-view_line_drawing.png)
gives an upper cover about .85 m long and roughly .92 to 1.08 m wide
when scaled by the wing span. The [maintenance manual](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=689)
shows a separate nose bowl and an upper cover with a centre hinge.
Compare the [early aircraft photographs](https://aeroresourcesinc.com/uploads/197202-1972%20Grumman%20American%20AA-5%20Traveler.pdf#page=1).
The versions differ. The projected contour, the recorded shaft and
the moving shadows constrain this installation more tightly than the
drawing does. Heights below are effective distances in that calibration.

[Bouguet and Perona](https://authors.library.caltech.edu/records/rc6w3-hcq77)
recover depth by moving a shadow across an object. Here each blade
supplies a moving occluder with a calibrated pitch, chord and phase.
Retain the [measured sun](sunlight.md), camera and rolling readout. At
each old mesh probe, subtract native Y′ from the mean of the two
neighbouring frames. Use enamel samples with a pilot value above 90
and both neighbours above 178. Exclude both ends of each second and
reserve the middle second of each three-second group for testing.
Positive drops clipped at 70 codes provide the fitting signal.

For a fixed bearing from the survey eye, vary forward depth by ±330 mm
in 10 mm steps. Intersect the light ray with the swept disc at each
trial point. Compare the vector of predicted coverage over time to the
measured pulses by normalized dot product. Keep locations with at
least eight drops over 15 codes, a score above .53 and a peak inside
±310 mm. Repeat on the older render to check the bias. In the
250–350 mm starboard band in the rotor frame the median depth change
is −90 mm at 51 pilot probes versus 0 mm at 53 engine probes.
Their interquartile ranges are
−110 to −60 mm and 0 to 0 mm. Near the shaft the pilot median is −40 mm
and the control gives −10 mm. The step size, uncertainty in the optical
pose and blade timing, and correlated samples limit absolute accuracy.

The initial shape solve used a 34 × 20 grid on the old upper surface.
Fit height above the shaft against lateral position and distance aft of
the disc, with a quadratic transverse crown whose coefficients vary
linearly between the front and back sections. Add quadratic rolls where
the metal turns into the bowl and sides. Refine the heights at 75 mm
lateral intervals with a smoothness penalty on second differences.
Compare the envelope to normal profiles of the upper silhouette in
training frames. [The independent scan](cowl.py) uses the old
[triangle samples](receivers.cpp) instead of that grid. At runtime the
[mesh](../../engine/traveler.cpp) evaluates only the two measured sections
and rounded returns. Both shoulders keep their outward normals as they
pass through tangency. Hidden sides are less constrained than the top.

## Light and movement

[Kouros et al.](https://openaccess.thecvf.com/content/WACV2026/papers/Kouros_Spec-Gloss_Surfels_and_Normal-Diffuse_Priors_for_Relightable_Glossy_Objects_WACV_2026_paper.pdf)
use separate normal and diffuse priors in glossy inverse rendering.
For this small surface we can fix shape first, then compare the same
paint in direct sun and in blade shadow. A simple cosine response made
the port slope too bright. For the pigmented layer use the incident
cosine divided by the sum of incidence and exit cosines plus .17 to
limit grazing gain. This regularizes a [single-scatter approximation](https://www.treyharrell.com/prman-notes/sig01.course48.pdf#page=66).
Fit the broad horizon reflection separately and retain the small solar
return with filtering for normal variation in a pixel. Sky fill and the
horizon survive a blade crossing. The [paint](../../shaders/traveler.frag)
uses the original weathering model and shares the aircraft's field
light, optic path and exposure. These are fitted radiances for one
daylight condition. A turn under the same sun checks continuity.

### Following a second stroke

Inspect frames 501–503 at (710, 736), 690 × 118 pixels. In frame 502
a faint stroke continues the visible propeller into the paint as its
solar shadow crosses well to the right. Mirror visibility and direct
beam visibility have different paths to the same rotating blade. A
reflection follows the eye, even with the aircraft attitude fixed.

[Crassin et al.](https://research.nvidia.com/sites/default/files/pubs/2011-09_Interactive-Indirect-Illumination/GIVoxels-pg2011-authors.pdf#page=7)
use a cone to estimate visibility in a glossy reflection. Here the
rotor is the moving object of interest, so the existing
[blade integral](../../shaders/blade.glsl) can evaluate its coverage
directly. The reflection uses the angular spread of the coating
(.054 radians) and the original phase, pitch, rolling scan and
exposure. Where the reflected cone sees sky, its narrow component
exchanges sky radiance for the dark back of the blade. Bound the loss
in each channel by the available coat reflection. The sky fraction
and spread are fitted approximations. The broad term keeps its sky
and ground average. Ground detail and the spinner remain unresolved.

Test points where the absolute pulse with direct shadow alone was
below five codes.
Among 51,336 held port observations the recorded pulse correlates
at .565 with the change due to the extra ray alone. Pulse MAE falls
from 1.617 to 1.369. The centre gives .429 and 1.376 → 1.191.
Starboard gives only .047 and 2.052 → 2.033. A single stronger
shadow could not explain these crossings or their separation.

## Hinge and windshield foot

The recorded silhouette rises on each side of the centre hinge. On the
smooth crown, sample the tangent every 1.5 mm across the central 150 mm.
Measure the four-pixel Y′ difference along each image normal and
interpolate its peak. Adding two rounded 1.6 mm returns increases
the median range of these offsets across the hinge from .96 to 1.77 px.
The pilot gives 3.45 px. On the 300 frames withheld from the shape fit
the median absolute displacement falls from .92 to .90 px. The right
return improves from 1.26 to 1.14 px while the left worsens from .82
to .84 px. The precise asymmetry is unresolved.

The [windshield installation](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=656)
has a retainer. A small raised feature crosses the bright bead near
`seam[9]` in the [lower frame](../../engine/traveler_sections.inc).
A folded keeper approximates its shape. Its actual construction is
uncertain. Inspect native frames 390, 538 and 616. Project the trim
tangent and upward normal about that station with the cabin track.
Over a 30 × 16 mm patch centred 4 mm along and 2 mm above the seat,
sample at .5 mm spacing and exclude the borders. Raising the adjacent
bead by .4 mm and including the keeper brings the held Y′ MAE from
18.29 to 17.22, relative to the revised shell before these small details.
On the full original joint label, the change in cowl shape and paint
raises RGB MAE from 32.864 to 32.982. The small details recover some
of the difference at 32.943, before adding the reflected blade. The
early right corner still shows a common registration error across
several fittings.

## What changes in motion

Compare the previous build `afd991e`, direct shadow only `42add02`
and reflected blade `51485f1`. Each F4 export contains the same 930
poses. The fixed cowl mask covers 71,405,408 pixels. The held subset
covers 23,039,360 pixels in 300 frames. We inspected several variants
on this split. It measures agreement within one recording.

| Measurement | Previous | Direct | Reflected |
| --- | ---: | ---: | ---: |
| Cowl RGB MAE, all | 10.411 | 9.739 | 9.653 |
| Cowl RGB RMS error, all | 18.699 | 17.889 | 17.800 |
| Cowl pixels within 16 codes on every channel, all | 76.92% | 81.02% | 81.49% |
| Joint RGB MAE, all | 32.864 | 32.943 | 32.954 |
| Cowl RGB MAE, held | 10.388 | 9.659 | 9.570 |
| Pulse MAE in Y′, held | 2.830 | 2.598 | 2.371 |
| Signed pulse correlation, held | .680 | .728 | .771 |
| Signed pulse correlation on the right, held | .533 | .662 | .665 |
| Whole frame RGB MAE, all | 8.706 | 8.679 | 8.676 |
| Whole frame temporal Y′ MAE, all | 3.874 | 3.848 | 3.839 |

The pulses come from 206,348 observations at fixed survey locations.
Beyond 150 mm starboard of the shaft, a simulated drop over 15 codes
coincides with a pilot drop below five codes 14.0% of the time, down
from 28.6%. At pilot drops over 20 codes the shadow is still too weak.
On the port shoulder the pilot mean is 40.5 codes and the revised
render gives 24.5. Near the shaft the means are 29.9 and 26.5.

Repeating the first two exports with only the eye pose changed to
`ff055a5` gives 10.394 → 9.682 cowl RGB MAE and .679 → .726 pulse
correlation. These comparisons measure decoded pixel agreement.
They cannot establish how immersive another flight feels.

## Repeating the checks

Use a native 1920 × 1080 limited-range BT.709 source. Keep a copy of
`build/survey-receivers` from `afd991e` and the same [audit labels](gaps.md)
for every paired export. These labels used the audit tool from
`536014a` with the `eec10e5` aircraft and track. Later geometry
or pose changes can move them. Retain all 16 native RGB samples
of each labelled 4 × 4 cell in the lower 400 rows, including edge
cells. Exclude the publisher graphics. The three movie arguments
follow the column order above. Run the film command once per
revision with its own shaders and output name.

```sh
make -f Makefile -f research/traveler/deck.mk build/fly build/deck \
    build/deck-test build/survey-receivers build/traveler-timing
build/fly --airfield --glasses --start 0 --seconds 31 --fps 30 --mute \
    --size 1920x1080 --film revised.mp4
OPENBLAS_NUM_THREADS=1 python3 -m research.traveler.cowl "$SOURCE" \
    earlier.mp4 direct.mp4 revised.mp4 --probe "$OLD_RECEIVERS" --labels "$CLASSES" --scan
python3 research/traveler/compare.py "$SOURCE" revised.mp4
build/deck-test
mkdir -p .cache/eye .cache/glasses
build/deck .cache/eye 1280 0 3
build/deck .cache/glasses 1280 1 3
build/traveler-timing 1920 410 96 0
build/traveler-timing 1920 410 96 1
```

Mode 3 turns the aircraft −46° and +52° under the same world sun.
It shifts the eye laterally by −64 or +73 mm and inspects the shell
at 1.42× and 2.4× magnification. Neither view exposed a hole or an
inverted shoulder. The [deck test](deck.md#repeatable-checks) passed
930 recorded poses, 930 stress poses, 2,193 lower cabin rays and
957 roof rays. No camera, propeller or windshield calibration changed.

On a shared Radeon 780M the mean cabin time rose from .288 to .330 ms
clean and .279 to .310 ms with glasses. Each build ran twice per mode
in forward and reverse order, measuring 96 frames from frame 410
after 96 warmups. The mean frame medians were 3.661 → 3.728 ms clean
and 4.643 → 4.718 ms with glasses. The two revised clean medians span
3.677–3.779 ms, so the change is small relative to run variation.
