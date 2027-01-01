# Occlusion of directional crowns

The [survey](succession.md) can put hundreds of thousands of crowns into
one view. On the first new coast grid the moving Olden inlet had 443,153
candidates, typically only 50 close mesh instances. The final atlas pass
accounted for 7.75 ms of 8.02 ms of forest timestamps on a Radeon 780M.
Forcing that pass to discard after vertex processing still cost 1.51 ms.
Keeping the coverage and depth calculations but skipping foliage radiance
cost 5.59 ms. Many small, overlapping quads contribute to the cost, even
on the far side of the nearest ridge.

## What can disappear safely

Fractional [fringes](coverage.md) need their background. Keep the order,
depth writes and all surface lookups for surviving trees. Test whole
billboards against the **current** terrain and aircraft depth before the
octahedral projection. Moving the eye, jittering or zooming does not
rely on the previous frame or any camera path.

* Reduce one depth level directly, as in Turitzin's
  [hierarchical depth buffers](https://miketuritzin.com/post/hierarchical-depth-buffers/).
  An 8 × 8 workgroup gathers four pixels per invocation. Take the
  minimum of the nonnegative reversed Z values in shared memory. Sky
  clears to zero and prevents a rejection. Round up the dimensions and
  clamp at partial edges so every input pixel participates. Only one
  level is useful here. A full chain, as in
  [FidelityFX SPD](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/single-pass-downsampler/),
  would spend more work on the largest projections.
* Bound all possible camera-facing quad rotations by a ball of radius
  `1.025 × length(boughSpan)` in crown space. This includes the 1.02
  multi-view expansion. For horizontal radius R, half-height H and a unit
  camera axis with vertical component z, stretching that ball multiplies
  its support by `sqrt(R² (1 − z²) + H² z²)`. This matters at low angles
  where an enclosing world-space sphere reaches far down the hillside.
* For a visible point at NDC coordinate n, `n W − X = ΔX − n ΔW`,
  where X and W are clip coordinates of the crown centre. Use
  `abs(n) ≤ 1` and include the lens offset. Round the resulting rectangle
  outward with a subpixel guard. Up to four gathers cover every touched
  tile. Keep the tree if the rectangle is larger than 4 × 4 tiles or the
  eye is too close.
* Bound the nearest possible depth with the maximum parallax pull from
  `boughNearFactor` and an extra 10 cm of clearance. The fragment shader
  can only move the depth farther. Reject strictly behind the farthest
  opaque pixel across the rectangle. No neighbouring tree is an occluder
  for this test.

The depth attachment is already in its sampled layout before the first
branch draw. Reuse that interval. Only the small R32 image transitions
from compute write to shader read and back on subsequent active frames
([Vulkan synchronization examples](https://docs.vulkan.org/guide/latest/synchronization_examples.html)).
The source D32 and destination R32 formats were already required. An
active 1920 × 1080 pass requests 1920 × 1088 depth values including the
clamped bottom strip, about 8.36 MB. Its 120 × 68 output is 32,640 bytes
before allocation padding. These are logical accesses. Physical DRAM
traffic depends on cache hits, compression and the repeated tile probes.
Lists smaller than 1,024 groups or one group per eight tiles bypass the
dispatch entirely. Each group holds up to 32 trees. In small telephoto
views the dispatch increased the land and forest sum by .02–.04 ms at
250–610 groups. Around 1,250 groups it broke even, while a wider
7,300-group banked view saved .23 ms.

## Fragment cost

The octahedral cell index varies even within a group of four adjacent
pixels on distant trees. Evaluate the atlas baker's frame directly from
the cell coordinates i, j. Multiplying its unnormalised vector by seven
gives horizontal coordinates `(i+j−7, i−j)` and vertical coordinate
`7−(1+bias)(abs(x)+abs(y))`. The two horizontal coordinates cannot
both vanish on the even grid. Two independent normalisations replace
a variable lookup in a 64-vector constant table. This changes rounding
slightly. All material samples, weights and silhouette thresholds remain
the same. The same calculation also serves the Kerrville atlas.

## GPU checks

Use the 82d792c renderer on both sides, adding the two changes above to
one copy. The first three flights used the restored island survey from
ec6a76e on both sides. Remaining flights used 82d792c assets, including
the sparse inlet before restoration. Vulkan validation and synchronization
checks were enabled on the shared Radeon 780M.

For timing, rotate among the original, depth-only and combined crown
pipelines at each successive camera position within one process. This
reduces clock drift. The original skips reduction. The shadow pipelines
stay common to all three. Every column below gives the median of 24
positions in GPU milliseconds, before readback. The depth reduction
appears in either land or the near forest timestamp depending on which
passes run. Their sum with the atlas includes it in both cases.

| Flight | Atlas, original → depth → both | Land + forest, original → both | Whole frame, original → both |
|---|---:|---:|---:|
| Coast 2194 × 758 | 1.030 → .889 → .872 | 3.133 → 2.990 | 10.984 → 10.911 |
| Steep fjord 1080p | 6.516 → 5.040 → 4.789 | 10.401 → 8.832 | 16.613 → 14.804 |
| Olden inlet 1080p | 6.937 → 6.380 → 6.164 | 10.705 → 10.037 | 17.640 → 16.839 |
| Sparse inlet 1080p | .011 → .011 → .010 | 4.252 → 4.290 | 10.811 → 10.943 |
| Dense F4 1080p | 4.847 → 4.429 → 4.218 | 12.570 → 12.137 | 20.004 → 19.461 |
| Quarry 940 × 553 | 1.514 → 1.521 → 1.435 | 3.073 → 2.992 | 4.163 → 4.072 |

Separate 24-frame runs of the two complete renderers gave atlas medians
of 1.048 → .880, 5.984 → 4.471 and 6.313 → 5.797 ms on the first three
flights. Individual whole-frame measurements can drift both ways. In
the 48-frame dense F4 run, atlas time fell from 4.06 to 3.63 ms while
frame time rose from 18.67 to 19.10 ms. The sparse inlet has only three
groups, performs no reduction and shows no meaningful atlas gain. The
quarry also skips reduction and benefits from the direct frame calculation.
Across the sixfold zoom the atlas disappears entirely near the end.
Mean interleaved forest time over all 72 positions was 2.53 → 2.38 ms.

On this device the 1080p tile image requires 64 KiB of actual allocation,
or 40 KiB for the coast view. Creating the additional image, descriptors
and compute pipeline cost .59–.80 ms with a warm driver cache. Across
seven paired initializations the complete renderer took 1.19–1.40 s
before and 1.18–1.33 s after. This variation is too large to infer an
overall startup gain. A forced binary-coverage fallback also passed
validation with the reduction enabled and disabled.

An extra compute pass writing per-tree visibility bits and a tighter
oriented-quad test both failed to improve on the stretched-ball bound.
Nor did rotating the triangle indices to share one provoking vertex.
Shrinking the quad can lose real tips from the directional captures.
The shipped path retains the full quad and the original draw order.

## Image checks

For images, run each complete renderer independently with the same
motion, temporal phases and survey. Across 24 full frames of each
restored coastal view, the depth test alone changed no RGB code by
more than two out of 255. Including the frame calculation the largest
change was seven, with fewer than .002% of RGB values changing on each
flight. At the quarry and through the sixfold zoom the mean absolute
change was below .00006 codes. The zoom's mean absolute luma change
after focal-length reprojection was 2.461 in both runs.

Predictive F4 coding can spread small rounding differences across later
frames. In the 48-frame dense run the mean absolute RGB difference was .261
codes. In a 630 × 340 window at (880, 320), the high-frequency luma RMS
after subtracting a 1-pixel Gaussian was 5.936 before and after. Warping
the frames by the same baseline flow gave a temporal residual standard
deviation of 2.964 → 2.965. On game route 1 at four seconds the maximum
RGB change was one code in the cockpit and four with glasses. At
Kerrville it was two at 13 seconds and zero at 24 seconds.

Native crops of the route 1 hillside from 56196c0 and 118a3ce still show
the earlier spotted canopy. Both 82d792c and the revised renderer retain
the fuller overlapping stands. The [Hoven photograph](https://commons.wikimedia.org/wiki/File:Oldedalen_from_Hoven,_Stryn,_Vestland,_Norway,_2025_May.jpg)
shows cooler shade and more varied crowns than the game. This work
preserves the existing colour and structure.

## Repeating the flights

Build the same [harness](approach.cpp) against each renderer. Use an
identical asset directory for both. The `time` columns are frame number,
atlas, all forest timestamps and whole frame. Replace `/dev/null` with
distinct output paths to compare raw RGBA frames.

```sh
make -s -j2 -f Makefile -f research/branches/atlas/lab.mk build/crown-flight
export EF3_OUTCROP=8
for view in coast fjord inlet quarry gully
do
    tools/validate build/crown-flight /dev/null "$view" 24
done
tools/validate build/crown-flight /dev/null dense 48 glasses
tools/validate build/crown-flight /dev/null zoom 72
```
