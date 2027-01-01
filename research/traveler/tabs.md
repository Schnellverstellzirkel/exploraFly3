# Upper window clips under head motion

The [left glance](https://youtu.be/SvJ_o_QdmI0?t=133) shows two short
straight edges against the side sky. They reappear on
[short final](https://youtu.be/SvJ_o_QdmI0?t=143). Their ends stay sharp
across the turn in the [retainer](rebate.md). The earlier continuous
second reflection followed the curvature of that turn and filled in
the gap between them.

The [AA-5 canopy drawing and text](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=617)
separate the retainer, felt and window as items 10, 11 and 12.
[Chapter 56](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=654)
specifies 0.125-inch acrylic and allows tint. A short tab seen against
the sky at frame 777 gives about 5 levels of blue over red through its
middle. The adjacent sky gives 29. I model both as opaque folded clips.
Their exact construction, alloy and dimensions remain inferences from
this aircraft.

## Survey and model

* Following the [multiview line study](https://openaccess.thecvf.com/content/CVPR2023/papers/Liu_3D_Line_Mapping_Revisited_CVPR_2023_paper.pdf)
  and [recent joint line and point reconstruction](https://www.tandfonline.com/doi/full/10.1080/17538947.2026.2643500),
  combine perpendicular distances to each projected line with separate
  sightings of the end corners. A dark centre with bright flanks gives
  good cross-edge information and little constraint along the line.
  Use the known [eye poses](eye_joint.md), 18 corner sightings and a
  robust Cauchy fit with weak depth and direction priors. Keep entire
  seconds 1, 4, …, 28 and frames 864–876 out of that fit. On 7,211 and
  698 check detections the two median absolute perpendicular distances
  are 1.13 and 1.77 px. Adjacent samples share pixels.
* Round the clip endpoints and move them up to 4.8 mm to seat both
  on the rail. The [mesh](../../engine/traveler.cpp) uses closed
  58.8 and 25.4 mm stamps in 1.44 mm stock. The edge radius flattens
  across the thickness. Transform normals by the reciprocal stretch.
  The new canopy section follows the upper bearing and depth estimates,
  retaining the existing lower lip. Adjust the common tangent at the
  turn to preserve the preceding edge. Rebuild the [shell](header.py)
  against the new boundary and the original four bolt seats.
* The [clip finish](../../shaders/traveler.frag) uses the engine's
  filtered brushed grain. Distinguish the wide source at the window
  from a narrow highlight along the fold. The
  [finite light study](https://arxiv.org/abs/2408.13611) motivates
  separate angular widths. Here the sky, lit opening and folded
  reflection use smooth analytic terms. No individual glitter particles
  are sampled. Both views use the same material.
* Stop the [secondary return](../../shaders/traveler_screen.glsl) at
  the clips. Use the 6.35 mm round trip in the acrylic. The seven
  Hermite knots now cover −25 to +5 mm up the original sheet at 5 mm
  intervals. [Reprojection](glaze.py) over 930 poses including both
  tapers gives 0.016 mm p95 and 0.078 mm maximum edge error against the
  actual spline.

## Reproduction

Use the [native export convention](bond.md) and a writable scratch
directory. Pass the original section to both films for common support.

```sh
git show 27fed52:engine/traveler_sections.inc > "$D/control.inc"
python3 -m research.traveler.tabs "$SOURCE" "$BEFORE" "$AFTER" --sections "$D/control.inc"
python3 research/traveler/header.py "$D/rig" --sections engine/traveler_sections.inc
cmp "$D/rig/kerrville.shell.zst" assets/kerrville.shell.zst
cmp "$D/rig/traveler_pad.inc" engine/traveler_pad.inc
make -f Makefile -f research/traveler/loft_normals.mk \
    -f research/traveler/deck.mk -f research/traveler/seat.mk \
    build/survey-header build/traveler-loft-test build/deck-test build/traveler-seat-test
for test in survey-header traveler-loft-test deck-test traveler-seat-test
do
    "build/$test"
done
```

Compare 27fed52 and 2657fa3. At native resolution inspect x 571–864,
y 0–169 at frame 465, and x 45–338, y 130–299 at frame 777. Score the
strip from 24 px outside to 44 px inside the old rail. Exclude the
publisher graphics and require both frames of every temporal pair to
pass. The 298 further checks exclude inspection frames from the
line-fit check set. The earlier camera fit and initial inspection
used this flight. This is a within-flight check.

| Native image addresses | RGB MAE | Temporal Y′ MAE |
|---|---:|---:|
| Preceding turn | 14.19 → 14.00 | 12.66 → 12.54 |
| Long clip | 17.70 → 15.49 | 16.51 → 15.67 |
| Short clip and end | 23.51 → 19.11 | 18.22 → 16.85 |
| Entire strip, 9,802,208 pixels | 18.38 → 16.09 | 16.15 → 15.35 |
| Entire strip, 298 checks | 19.34 → 16.29 | 16.05 → 14.69 |
| Entire strip, frames 864–876 | 40.18 → 31.95 | 28.13 → 27.11 |

Following moving profiles on the old rail instead, the 298 checks
give 19.25 → 16.08 RGB and **4.72 → 4.89** temporal Y′. The short
clip accounts for that temporal loss. Its observed dark edge still
deviates by several pixels near the end. In the 13 near-sun frames
the preceding turn alone loses 0.80 RGB. A broad gold reflection
in the recording crosses the opaque liner near frame 869. Its origin
remains uncertain.

At source seconds 131 and 142 the same native strip averages 20.14
and 20.15 RGB on single captures from 56196c0 and 118a3ce. The paired
films give 15.22 and 13.41. Full-frame error over all 930 frames
changes from 7.4495 to 7.4255 RGB and 3.6578 to 3.6533 temporal Y′.
681 frames improve in RGB. The largest gain is 0.281 at 864 and
largest loss 0.064 at 858.

## Geometry and cost

The four test binaries check 900 closed clip edges, both rail contacts,
the exact liner joins, 3,150 sight rays, 930 recorded and 930 stress
poses and 14,871 seat transitions. Minimum seat clearance remains
94.29 mm. Five more settled views in both modes cover the two clips,
bend, sill, roof and far window. The indexed cabin has 50,420 vertices.

On a shared Radeon 780M switch the cabin mesh and both affected
pipelines in one process. Alternate ABBA and BAAB at 1920 × 1080 after
12 warm-up poses. For 82 poses at stride 11 from frame 58 and for
430–511, the median paired change of cabin plus airport is within
0.012 ms in each view mode. Holding a left glance of −242 horizontal
and −61 vertical counts at 0.0022 rad per count adds 0.019 ms in
both modes. The cabin pass saves 0.017 ms on that glance while the
airport pass adds 0.032–0.036 ms.
