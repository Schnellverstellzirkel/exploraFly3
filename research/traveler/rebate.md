# The side window retainer in motion

Follow the thin bright edge where the port window turns up toward the
canopy in the [pilot's approach](https://youtu.be/SvJ_o_QdmI0?t=118).
The brightest part moves across the width of the strip. During the turn
the bright edge broadens and divides in two. In the previous build the
edge went dark at much the same time. This persisted after registering
the cross sections independently for changes in viewpoint.

## Separate shape and light

The [AA-5 canopy drawing, detail B](https://www.macmak.com/flying/AA5B/AA5_Maintenance-manual.pdf#page=617)
labels the retainer, felt tape and window separately. The
[bonded windshield](bond.md) meets the other side of the post. The exact
finish and section are uncertain. A formed alloy strip over a dark
compressible backing fits the two bright ridges and the dark land.

* Measure relative motion across the strip with normalized correlation
  against a temporal median for each station in each film, sampled about
  every fifth frame. Difference the two sets of displacements over short
  intervals and compare to the change in parallax for 1 mm additional
  range along the survey ray. Near the elbow, stations 7.5–8.5, the
  best range change for the front edge was 2.9 mm. This lowered the
  mean absolute displacement error from 1.13 to 1.11 px. The land
  preferred zero change and stayed at 0.82 px.
* In the aligned profiles at stations 6.9–7.5, take the peak of the
  first eight pixels inside the opening. As the solar component along
  the upward axis of the side pane went from 0–0.075 to 0.2–0.3, the
  median peak rose from 223 to 246 Y′ codes on the real strip. In the
  previous build it fell from 236 to 219. A short dark break near
  station 7.63 remained in both lighting conditions.
* Sweep a twelve-segment folded section between the [survey edges](rig.md).
  Its height varies from tenths of a millimetre on the upright to almost
  3 mm above the nominal camber at the shoulder. A narrow interruption
  in the front roll models the break. This could also be local wear.
  Keep all 61 aperture samples fixed. Seat the return under the aft
  rail, and carry the same sections around the opposite window.
* Looking left and down exposed a separate discontinuity. Below the
  last survey ring two black strips met a single straight panel. Carry
  the seal, liner and retainer sections around the bend and into the
  sill socket. Preserve the four incoming tangents, taper the relief,
  and reduce curvature toward the base. Fourteen spans keep the chord
  error along the bend below 0.25 mm. The lower contour is inferred
  from the upper post and sill. The landing sequence gives little
  evidence for its exact shape.

The [material](../../shaders/traveler.frag) treats the two exposed
folds as narrow arcs. A tangent from the 3D surface and the strip
coordinate gives the direction of brushing. Reflection favours the
light and eye having opposite components along that tangent. Roughness
and polish vary with filtered grain attached to the part. Following
[Kneiphof and Klein's analysis of glints from finite sources](https://arxiv.org/abs/2408.13611),
account for how much of a bright lobe reaches the strip. Here a clipped
cone approximates the bright patch admitted through the window. We
evaluate the mean response deterministically, without counting
individual facets. Broaden each arc by its projected footprint and
reduce its height by the same ratio to preserve integrated brightness.
The lobe widths, albedos and occlusion angles are estimates. The
[acrylic return](glaze.md) is a separate optical path.

## Verify

Use the exports and tests in [the bow study](bond.md), then run

```sh
python3 -m research.traveler.rebate "$SOURCE" before.mp4 after.mp4
```

[rebate.py](rebate.py) projects 455 stations in the two films with the
same eye and readout. Sample native RGB along the image normal, from
the clear edge to the liner or 60 px, whichever comes first. The moving
highlight measure is the mean Rec. 709 Y′ of pixels 1–5 just inside the
edge. Require at least half the zone to be visible for this measure.
Compare the two time series by absolute error and Pearson correlation.
No profile alignment enters these results.

The sparse rendering trials used frames 0, 90, 150, 240, 330, 360, 450,
465, 510, 630, 690, 720, 780, 810, 870 and 900. Withhold whole seconds
1, 4, …, 28 from the light fit. This checks 300 frames of the same
flight. Earlier shape, camera, tracking and inspection work used the
full sequence.

| Reserved seconds | RGB MAE, d2b0ab1 → 4095524 | Highlight MAE | Correlation | Frames with highlight |
|---|---:|---:|---:|---:|
| Post | 13.52 → 9.93 | 11.34 → 10.76 | .755 → .730 | 178 |
| Curve | 10.92 → 10.45 | 28.57 → 18.05 | −.205 → .470 | 285 |
| Bend | 20.02 → 18.89 | 35.25 → 13.54 | −.594 → .743 | 254 |
| Arch | 29.60 → 27.63 | 19.55 → 12.96 | −.689 → .463 | 59 |
| Whole strip | 15.28 → 13.24 | 17.87 → 8.42 | −.175 → .777 | 242 |

Pool native pixels in the original ec6a76e [ownership map](gaps.md),
including both interior and edge blocks attributed to Reveal. Use the
same segments and publisher exclusions as for the bow. Temporal Y′
error compares changes at the same pixel in consecutive frames.

| 930 frames | ec6a76e | d2b0ab1 | 6378d6b | 4095524 |
|---|---:|---:|---:|---:|
| Retainer RGB MAE | 17.565 | 17.564 | 14.600 | 14.596 |
| Retainer RGB RMS | 25.188 | 25.189 | 22.399 | 22.390 |
| Retainer temporal Y′ MAE | 12.076 | 12.076 | 11.129 | 11.124 |
| Full RGB MAE | 7.818 | 7.645 | 7.602 | 7.599 |
| Full temporal Y′ MAE | 3.696 | 3.684 | 3.667 | 3.662 |

Of the 930 frames, 740 improved in full RGB MAE relative to d2b0ab1
and all improved over ec6a76e. Relative to d2b0ab1 the largest gain
was 0.469 at frame 469 and the largest loss 0.050 at 337. For a native
comparison of the lower post in the deep left glance, inspect the
bottom 350 rows of columns 50–450 at frame 469. At source times 131 and
142 s the fixed retainer region gave 22.42, 22.42, 15.85 and 12.86 codes
on 56196c0, 118a3ce, ec6a76e and 4095524. The two early builds used single
captures and predate several other changes.

The complete post now shares 114 edges with the gasket and 74 with
the retainer. The 3,936 gasket and 2,736 retainer triangles passed the
normal checks and the seat and ray tests passed. Two interleaved runs
per build on a shared Radeon 780M gave mean cabin GPU times of 0.342
and 0.354 ms with glasses, 0.375 and 0.365 ms unaided for ec6a76e and
4095524. Clock and load variation is comparable to the differences.

The upright still loses some correlation in the reserved seconds.
The far end of the return is visible for relatively few frames and
still has large registration errors, particularly in the left glance.
