# Overhead canopy release

At 146.5 s in [the landing](https://youtu.be/SvJ_o_QdmI0?t=146), inspect
541 × 338 pixels from (1379, 0) in the native 1080p picture. Follow the
lower edge through the turn and back to 120 s. The old straight silver
edge hid the recessed channel. The black grip extended across the light
trim and the cover and strike stayed almost equally dark as the nose
pitched. The [AA-5 series drawing, Fig. 202](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=620)
identifies the housing, guide, link, lever and handle. The
[replacement moulding](https://grumman-parts.com/product/interior-cabin/grumman-interior-plastics-and-panels/canopy-latch-cover-p-n-512344-54/)
helps interpret the rounded shoulders. The exact serial variant, hidden
mechanism and finish of this aircraft are uncertain.

## Geometry and light

Keep the [rig](rig.md) fixed. [The survey](latch.py) registers each view
to a plane 525 mm ahead in the cabin. Match 27 patches using normalized
correlation in a ten-pixel neighbourhood. Reject peaks below .64 or at
the boundary, interpolate the peak in both directions and project back to
the native picture. Fit one rigid 3D point to each set of bearings with
a soft L1 loss at .6 px, weighting residuals by correlation. There are
673 observations in 43 views. Median reprojection errors were .72 px at
the bottom left of the strike, .81 at the lip and 1.04 at the grip. The
middle of the long rail slipped along its edge, with a p90 error of 10.21 px.
The short baseline leaves depth uncertain even on strong matches.

The fitted lip ends differ by about 65 mm across the cabin, 23 mm in
depth and 13 mm in height. [The mesh](../../engine/traveler.cpp) seats
the skewed channel against a separate strike. Both bright folds have
their own relief. The cover has a curved slot around the red indicator,
a rolled underside and a varying rise into the roof. The trim behind
the catch turns back into the liner along the sides of the compass
mount. An earlier flat sheet cut across the arch when seen from the
other seat. The mechanism stays latched.

Two useful ideas from [SGS-Intrinsic](https://openaccess.thecvf.com/content/CVPR2026/papers/Niu_SGS-Intrinsic_Semantic-Invariant_Gaussian_Splatting_for_Sparse-View_Indoor_Inverse_Rendering_CVPR_2026_paper.pdf)
and [MaterialRefGS](https://arxiv.org/abs/2510.11387) are to keep material
properties consistent across views and separate reflections from body
colour. For instance, the median grey value on the rail near the left end
was about 85 early and 59 late, while the grip stayed near black.
The [shader](../../shaders/traveler.frag) uses sun incidence on the
aircraft's horizontal plane as a proxy for light bounced from below,
with separate reflected lobes for the coaming and side opening.
Two local distances approximate contact occlusion of the roof lining.
All shading follows the physical parts and the eye.

## Moving comparison

Compare `02afbfe` with `12f5f96` using native RGB readback before video
encoding and the decoded reference, without image registration.
Render frames 0–204, 205–404, 465–699 and 700–929, preceding each
window by up to 18 frames for sensor history. Of the 930 poses, 786
have visible hardware at the centres of 4 × 4 pixel groups in the old
mesh. Within 32 px of its bounding rectangle, rasterize both cabin
meshes at pixel centres with the measured pose. Count visible triangles
from TopCover through Indicator. Also take the union of both supports,
then expand it 14 px in both axes to include the surround. Change error
is absolute error in consecutive Rec. 709 Y′ differences where the
previous pixel also lies in the expanded region.

| Region | Pixels | RGB MAE | RGB RMS | Signed Y′ | Change MAE |
| --- | ---: | ---: | ---: | ---: | ---: |
| Old hardware | 30,762,646 | 25.32 → 13.31 | 35.43 → 19.85 | −10.73 → +2.49 | 6.81 → 6.28 |
| Union | 31,325,365 | 25.75 → 13.57 | 35.92 → 20.19 | −9.84 → +2.82 | 7.10 → 6.46 |
| Expanded | 38,425,417 | 25.58 → 14.49 | 35.60 → 21.80 | −7.98 → +3.52 | 7.38 → 6.43 |

Omit the fitted views and their two nearest frames on either side from
frames 205–699. On the 321 remaining visible frames old-mask RMS fell
from 38.14 to 21.72. The shiny catch still runs 8.18 Y′ codes bright
on its old support, with change error up from 8.84 to 9.57. The adjacent
liner remains too bright. Isolated game captures at 24 s on the old
hardware mask give RGB MAE 24.70, 24.69 and 11.03 for `56196c0`,
`118a3ce` and this revision. These include all intervening changes.

On a Radeon 780M the cabin pass averaged .248 → .270 ms in glasses and
.262 → .271 ms in the clean view, two runs per build in A–B–B–A order.
Whole-frame GPU medians varied by .52 ms with glasses. Clean views from
both seats also used the fallback draw path. The geometry check reports
2,322 closed edges and zero handle intersections with the surround.

```sh
git show 02afbfe:assets/kerrville.track > .cache/old.track
python3 -m research.traveler.latch "$SOURCE" --track .cache/old.track --csv .cache/latch.csv
make -f Makefile -f research/traveler/lab.mk build/survey-header build/traveler-timing
build/survey-header
build/traveler-timing 1920 802 96 1
build/traveler-timing 1920 802 96 0
```
