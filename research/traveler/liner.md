# Windscreen bow and port shoulder

Follow the left post in [the landing](https://youtu.be/SvJ_o_QdmI0?t=118)
from 118 through 149 seconds. In the native 1920 × 1080 frames, inspect
540 × 168 pixels starting at (40, 340) at 131 s and (0, 0) at 146.5 s.
The bright face stays much the same width where the post widens. In the
turn the blue-grey finish continues above the side opening. Previously
the bright strip narrowed with the header, coarse waves crossed the
post, and a diagonal olive triangle cut across the shoulder.

The [AA-5 parts book, Fig. 6](https://gpa.grumman-parts.com/wp-content/uploads/2020/02/AA5-Roscoe-9-1975-OCR.pdf#page=68)
shows the bow and retainers. [Fig. 39](https://gpa.grumman-parts.com/wp-content/uploads/2020/02/AA5-Roscoe-9-1975-OCR.pdf#page=216)
and [its inventory](https://gpa.grumman-parts.com/wp-content/uploads/2020/02/AA5-Roscoe-9-1975-OCR.pdf#page=219)
distinguish the forward panels, insulation, headliner and latch cover,
and identify Royalite at the rivets. [Replacement parts](https://vantageassoc.com/schematics/index/view/id/264/)
and [a Royalite sheet specification](https://www.spartech.com/product-details/royalite/r21)
inform the thermoformed plastic assumption. The recording leaves the
actual grade, grain, colour under neutral light and rib depth uncertain.

## Shape and illumination

At mesh creation, project each [fitted vertex](header.py) onto the
nearest segments of the two openings. Keep distances in metres. A
shallow quartic rise spans 42 mm along the upright and fades before
the seats and arch. Its peak of 1.2 mm is an estimate. The
[builder](../../engine/traveler.cpp) adjusts the normal for the slope
across the rib. On this shell 110 vertices move. The 306 boundary points,
52 seat samples and every fastener triangle remain unchanged. The minimum
signed distance to any of the original 2,388 face planes from the 930
eyes remains 135 mm. The shoulder shares all 20 contact edges with the
post and six with the pad end, then runs back above the port rail.
The very top of the cambered return can turn away from the pilot
outside the recorded field. The mesh remains closed at that joint.

To separate shape from lighting, group residuals by these distances
and by sun incidence on the airframe. For example, on the old shell
the game ran about 10 Y′ codes dark on the centre of the bright face
at the bend, yet more than 40 bright immediately beside the lock.
[EON](https://jcgt.org/published/0014/01/06/) discusses energy balance
for rough diffuse surfaces. [Hemispheres](https://advances.realtimerendering.com/s2024/content/Roughton/SIGGRAPH%20Advances%202024%20-%20Hemispheres%20Presentation%20Notes.pdf#page=55)
describes integrating diffuse visibility over a cone. We use a cheaper
approximation for the broad cabin sources. The [vertex stage](../../shaders/traveler.vert)
evaluates two cosine factors toward the opposite window and coaming.
The [fragment stage](../../shaders/traveler.frag) adds warm bounced
light in proportion to deck illumination and a cool return along
the side opening. Two terms of the form R²/(d² + R²) approximate the
projected solid angles of the rail and housing. The binding on the
pad turns down into the bounced light. Filter the millimetre grain
by its projected footprint. Both viewing modes use these surfaces.

## Motion test

Compare `1b8c50c` with `ee33c23` at 30 Hz, taking the native RGB readback
before encoding. Use the same decoded reference and caption exclusions
as [the error survey](gaps.md). Start the four windows at frames 0, 232,
464 and 696, with up to 18 prior samples for history. At native pixel
(4u + 2, 4v + 2), retain the old FrameLiner triangles visible in the
unjittered cabin projection. Sample the pixel itself, without averaging
or aligning the pictures. Change measures absolute error in consecutive
Rec. 709 Y′ differences where the previous sample also belongs to the
shell within the same window.

| Region | Samples | RGB MAE | RGB RMS | Signed Y′ | Change MAE |
| --- | ---: | ---: | ---: | ---: | ---: |
| All 930 poses | 18,580,767 | 7.60 → 4.67 | 10.99 → 7.52 | −1.45 → +0.38 | 1.52 → 1.36 |
| 300 reserved poses | 5,911,948 | 7.43 → 4.41 | 10.70 → 7.19 | −1.16 → +0.80 | 1.50 → 1.31 |
| Last 234 poses | 5,300,524 | 7.88 → 5.18 | 12.42 → 8.78 | +2.88 → +0.54 | 1.69 → 1.49 |

Use every 15th frame plus the last to examine the surface response,
excluding seconds 1, 4, 7 through 28 in steps of three from the fit.
These reserved seconds check the same flight. Motion and earlier
geometry work used the full recording, and some inspection crops overlap.
Also exclude frames within three of the regular samples and five of
the inspection views. For those 125 poses RGB MAE goes from 7.37 to
4.34 and RMS from 10.67 to 7.10. Across all frames MAE improves on 910.
The inspection frames were 0, 52, 90, 180, 250, 303, 360, 390, 423,
476, 518, 580, 631, 659, 720, 756, 806, 855, 901 and 929.

On 426,800 pure 24 × 24 tiles, subtract each frame's mean over these
tiles and correlate tile mean Y′ with the recording. Correlation rises
from .524 to .770. Within-tile RMS contrast stays low at 1.83 against
2.79 recorded. The side-window edge still has larger registration
errors in the turn. On 20 native inspection views the old binding and
piping masks give RGB MAE 11.3 → 5.3 and 9.1 → 4.2. The old shoulder
triangle and adjacent roof strip have just 435 samples, 16.2 → 2.5.

Single-frame game captures at 13 s give RGB MAE 6.26, 6.27 and 3.99
on the old liner support for `56196c0`, `118a3ce` and `ee33c23`.
At 24 s the corresponding results are 7.89, 7.89 and 4.12. These
include other changes to the game. Both seats and a close view of
the upright were also checked without glasses or multi-draw support.
The bright side reveal, leads and fastener shading remain separate
from this work.

## Cost

The geometry uses two fewer vertices and 57 more indices. Median CPU
time over 21 calls to build the complete cabin at load increased from
3.83 to 4.77 ms. There is no extra draw or per-frame CPU pass.

On a Radeon 780M, separate 1080p runs from frame 802 produced cabin
times between .294 and .433 ms. Even the terrain pass varied from
.244 to .364 ms. To reduce the effect of this variation, alternate
both mesh and shader in a single process, rendering each pose twice
and reversing the order every pair. Use 64 warmups and two passes over
poses 802–897. Mean cabin GPU times over 192 pairs were .349 → .357 ms
with glasses and .258 → .263 ms unaided. Whole-frame means were
4.858 → 4.868 and 3.047 → 3.057 ms respectively. Individual glasses
pair deltas varied widely, with a 10th to 90th percentile range of
−.273 to +.258 ms.

To check the shared edges and time each revision separately, run

```sh
make -f Makefile -f research/traveler/lab.mk build/survey-header build/traveler-timing
build/survey-header
build/traveler-timing 1920 802 96 1
build/traveler-timing 1920 802 96 0
```
