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
