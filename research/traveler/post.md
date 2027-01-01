# Curvature of the lower port window

The [first light test](rebate.md) left an error during the deepest left
glance in the [pilot footage](https://youtu.be/SvJ_o_QdmI0?t=133). At
frame 469 the aperture edge reached column 238 near the bottom of the
image. The rendered edge was 88 px too far left. The strip also slid
laterally by several pixels on shallower turns. Both the dark edge and
the bright shoulder showed the same direction of motion. At the top
of the window these two estimates disagreed.

## Rigid survey

[SketchSplat](https://arxiv.org/abs/2503.14786) motivates fitting a
small set of curve parameters directly across multiple views.
[Zheng et al.](https://openaccess.thecvf.com/content/WACV2025/papers/Zheng_3D_Edge_Sketch_from_Multiview_Images_WACV_2025_paper.pdf)
use tangent geometry to constrain edge correspondence. Here the two
curves already have a fixed topology and a [camera solve](eye_joint.md).
An observed contour sample can slide along the projected tangent. The
perpendicular distance to the closest projected chord constrains the fit.

1. [Scan](post.py) along normals to both prior contours in native luma.
   At the window look for a bright to dark step followed by recovery.
   At the liner look for a shallower drop nearby. Measure the bias of
   each detector relative to the geometry from the median over the
   control render at each station. Near the end of the survey there is
   a wider search. Below that, continue the measurements across rows
   where the post runs nearly vertically to the sill.
2. Move four knots of each cubic curve. Use millimetres along the survey
   ray, across the curve and along it. Taper the change into the fixed
   upper window with second difference penalties. Couple the two edges
   softly to account for varying width and depth. The last two lower
   samples have a weak lateral prior based on the [side rail and
   interior skin](../../engine/traveler_panel.inc). No camera, lens,
   motion or per-frame parameters enter the 24 unknowns.
3. Use the same five chords per interval as the engine. At each iteration
   reproject with readout, select correspondences and solve a robust
   weighted linear system. Hold the readout displacement fixed within
   each linearization. Continue the lowest chord along its tangent for
   the extra observations. In the engine the lower moulding rounds off
   into the sill, so inspect the actual rendered contours there.
4. Rebuild the [one-piece liner](liner.md) from both boundaries. The
   lower aperture moved up to 57 mm forward. The new end of the bow
   sits about 302 mm to port of the survey eye in aircraft axes. The
   [AA-5 canopy drawing](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=617)
   supports a continuous retainer to the rail. The footage gives only
   a short baseline on the bottom section and the absolute range there
   remains uncertain. Preserve the upper lip normal from the first
   survey. The [acrylic projection](glaze.md) retains the same seven
   coefficients and maximum error of 0.129 mm.

## Reproduce

Use the same [segmented 31 s export](bond.md) from 4095524 for the
control, with the original 1080p pilot sequence. Use a fresh cache path
for each set of inputs. Only the two generated model files go in the
engine, the section header and the compressed liner.

```sh
git show 4095524:engine/traveler_sections.inc > "$D/control.inc"
python3 -m research.traveler.post "$SOURCE" "$BEFORE" "$D/control.inc" "$D/stage" \
    --cache "$D/observations.npz"
python3 research/traveler/header.py "$D/stage"
git show 9b910dc:engine/traveler_sections.inc | cmp "$D/stage/traveler_sections.inc" -
git show 9b910dc:assets/kerrville.shell.zst | cmp "$D/stage/kerrville.shell.zst" -
python3 -m research.traveler.rebate "$SOURCE" "$BEFORE" "$AFTER" --sections "$D/control.inc"
```

For the later [upper clips](tabs.md), stage the assembled sections
directly with the header generator.

Keep seconds 1, 4, …, 28 and alternate frames in 458–478 out of the
least-squares fit. In these 310 frames the median and 90th percentile
of absolute normal error over 29,240 aperture detections went from
1.25 and 3.43 to 0.96 and 2.75 px. On 33,380 liner observations the
figures went from 4.05 and 13.00 to 1.47 and 3.85 px. The earlier camera
and geometry used the full flight. The fit checks and inspection crops
also informed model selection. These checks cover one aircraft.

## Native render

Use the same fixed [dense masks and native comparison](rebate.md) for
4095524 and 9b910dc. No picture alignment enters the scores. Exclude
the sparse comparison poses from the 310 frames for the last row.

| Sample | Full RGB MAE | Full temporal Y′ MAE | Retainer RGB MAE | Retainer temporal Y′ MAE |
|---|---:|---:|---:|---:|
| 930 frames | 7.599 → 7.571 | 3.662 → 3.648 | 14.60 → 13.34 | 11.12 → 10.36 |
| Frames 459–475 | 9.676 → 9.480 | 7.094 → 6.816 | 20.83 → 17.61 | 25.05 → 20.03 |
| Outside 440–489 | 7.581 → 7.555 | 3.547 → 3.538 | 14.47 → 13.24 | 10.59 → 9.95 |
| 296 further checks | 7.576 → 7.556 | 3.809 → 3.799 | 14.37 → 13.39 | 10.63 → 10.09 |

The full RGB error fell in 707 frames. Frame 463 gained 0.388 and
frame 476 lost 0.163. The liner improved from 5.230 to 5.179 and the
windshield seal moved slightly from 8.032 to 8.038. The elbow and arch
retain visible errors. The upright highlight correlation in the 300
original check frames rose from .730 to .874. In native unencoded crops
of frame 469, take the strongest dark edge with a local recovery along
rows 1040–1079. The median signed horizontal error fell from 88.2 to
1.6 px. Near row 780 the residual is still about 6 px.

The [mesh and clearance tests](bond.md) retained the 114 flange, 74 rail
and 69 pad contacts and 108.90 mm minimum seat clearance. The cabin
has 201 fewer triangles. At 1,920 × 1,080 on a Radeon 780M alternate
old and new geometry in the same process, exchanging the cabin storage
and index bindings and visibility bounds. Repeat each pose four times
in ABBA order, reversing the order on alternate poses. Use 82 poses at
stride 11 from frame 58, 82 from frame 430 at stride one and the first
set again with a settled left and down free look. The differences in
mean cabin time across the three sets ranged from −0.0004 to +0.0027 ms
with glasses and −0.0008 to +0.0031 ms unaided. Clock and workload
fluctuations are larger than these differences.
