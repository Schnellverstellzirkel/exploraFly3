# Recovering motion outside the airframe

The camera, cabin and world can all move relative to one another.
Features on a hand-held device or a canopy edge move very differently
from a distant ridge. Use [the rigid cabin solution](rig.md) twice.
It constrains the motion of the pilot and determines which observations
can belong to the outside world.

## Visibility and distant bearings

[The moving-scene BA work by Chen et al.](https://openaccess.thecvf.com/content/ICCV2025/papers/Chen_Back_on_Track_Bundle_Adjustment_for_Dynamic_Scene_Reconstruction_ICCV_2025_paper.pdf)
separates components with distinct motion. Here the actual foreground
mesh is available. Use it as a conservative visibility test.

* `survey-exterior` projects every indexed triangle of the live interior
  into each reference view. A tile is occupied if it overlaps the face
  bounds and all three projected half planes. Dilate the mask by two
  eight-pixel tiles for a tracking window. The undilated test covered all
  11,865,017 visible cabin pixels in 14 material captures at 1920×1080.
  It can reject nearby background pixels. The coverage test is offline.
* `skytrack.py` follows distinct corners near the skyline in both
  directions with pyramidal Lucas–Kanade flow. Check the visibility mask,
  [swept blade](rotor.md) and sky-to-ground contrast at both endpoints.
  A round trip alone can give very confident tracks on the compass. Four
  such points moved about 40 pixels while the actual ridge barely moved.
* Convert observations into world bearings using the same readout law as
  [the sensor](../optics/field.md). The measured angular motion of a
  distant feature still includes some parallax. Use a range prior for
  its expected displacement. Marginalise uncertainty in inverse range
  by adding a rank-one term along the projected displacement to the
  measurement covariance. This retains more evidence in the transverse
  direction. Use a heavy-tailed error model, limiting the combined weight
  of frames with many correlated features.
* Group the two endpoint rotation Jacobians into one sparse 6×6 block per
  frame pair. On 1,228 bearings the largest difference from centred
  differences with scan and parallax fixed was 0.00000023 px/rad.
  The fit uses gaps of one and four frames. Use independently tracked
  seven- and thirteen-frame gaps to check drift.

## Coupling paint, motion and head pose

The alternating bars are a poor nearest-neighbour target. Losing one
behind a propeller blade can move a local edge fit across one entire
pitch. The initial solution made exactly this kind of jump on approach.
Near the end it missed the deceleration and the stripe appeared on the
other side of the nose.

[Runway tracking and orientation estimation at WACV 2025](https://openaccess.thecvf.com/content/WACV2025/papers/Ferreira_Vision-Based_Landing_Guidance_through_Tracking_and_Orientation_Estimation_WACV_2025_paper.pdf)
and [marking-based localization](https://onlinelibrary.wiley.com/doi/full/10.1155/ijae/1555047)
motivate using multiple pavement features. For reconstructing a recorded
flight we have a further advantage. Future frames can help disambiguate
earlier observations.

1. Start from the old trajectory, seeding a reduction in speed through
   the flare and a small drift right. These estimates reflect this shot.
   The reconstruction uses a fixed focal length and the measured
   [crossfall](grade.md).
2. Project the entire [paint layout](markings.md) at trial headings.
   Score bilateral luminance contrast at the expected width on each
   stroke. Integrate the votes separately for shafts, dashes, blocks,
   bars and painted digits. Select a path by dynamic programming with
   robust transition costs for both skyline and airframe motion.
   Cross-check vertical placement with the contrasting ends of the
   threshold bars and the separate aiming blocks.
3. Jointly adjust all 5,580 world pose variables. Use oriented gradients
   normal to the exposed contours, plus the two pavement verges with
   their opposing contrast under the sun. Include ends of the dashes to
   observe motion along the strip. Decrease the search radius as the
   solution converges. Each observation contributes to a small local
   normal matrix. Skyline terms couple frames across time.
4. Regularise the motion of the *airframe*, using the separately measured
   camera-to-cabin transform. A quick head movement need not produce
   corresponding lateral acceleration. Keep the readout correction and
   the range covariance fixed during a linear step, then reevaluate both.
   The sparse solve only changes the first six channels of the track.
   Rendering and interpolation keep the same cost and data format.

### Reproduce

Use the [local recording and luma instructions](README.md) with the
[ground cache](canopy.md) and the earlier pose estimates. Run from the
project root. This also needs laspy, tifffile and the dependencies used
for the survey. Match the cabin geometry at the fit revision to reproduce
the same exclusions. The mask and source stay in scratch storage.

```sh
git show f8fa2d4:assets/kerrville.track > "$scratch/seed.track"
make -f Makefile -f research/traveler/lab.mk build/survey-exterior
build/survey-exterior "$scratch/seed.track" "$scratch/cabin.mask"
python3 research/traveler/rollout.py "$match" "$scratch/all/ground.npy" \
    "$scratch/cabin.mask" "$scratch/seed.track" "$scratch/new.track"
python3 research/traveler/skytrack.py "$match" "$scratch/cabin.mask" \
    "$scratch/seed.track" "$scratch/new.track"
```

The check tracks both paths against identical observations seeded from
the original solution. For each pair with at least seven correspondences,
take the absolute median component of the displacement residual. Report
angular error scaled by 1,575 px/radian at image centre. The two gaps
were excluded from the objective. They use the same video and cameras,
so this is a temporal consistency check, with no external position truth.

| Gap, valid pairs | Component | Earlier p50 / p90 / p99 | Revised p50 / p90 / p99 |
| --- | --- | ---: | ---: |
| 7, 685 | horizontal | 3.714 / 12.516 / 32.238 | .889 / 3.111 / 5.691 |
| 7, 685 | vertical | .517 / 1.440 / 2.829 | .375 / .899 / 1.256 |
| 13, 642 | horizontal | 6.004 / 16.812 / 47.161 | 1.177 / 4.922 / 8.099 |
| 13, 642 | vertical | .757 / 2.004 / 3.495 | .612 / 1.642 / 2.063 |

The last part of the roll is less constrained as the paint becomes worn
and the blocks pass under the nose. Flight speeds, headings and heights
are estimates useful for reconstructing the view in this game. The
calibration is unsuitable for navigation.
