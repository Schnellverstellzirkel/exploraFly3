# Shadow of the Kerrville perimeter fence

The [pilot's video](https://youtu.be/SvJ_o_QdmI0?t=118) shows a dark
band and individual posts across the grass beside the access road as
the first fence passes under the nose. The wire previously affected
camera rays only. A prototype intersecting spans in the terrain shader
increased that pass by about 8% relative to the unchanged resolve step
in a paired 170-frame test. The fence and sun are stationary here, so
capture the projection once with the other [solar pages](sun.md).

## Footprint and storage

[Filtering thin geometry in light space](https://diglib.eg.org/server/api/core/bitstreams/0fc014eb-f1ea-45e7-a87d-d8b4e4952e6d/content)
and [stable alpha testing](https://research.nvidia.com/labs/rtr/publication/wyman2017hashed/)
address shadow shimmer as a camera moves. Here the coverage function
is available analytically for any viewing direction. Use the same
[cloth, post intervals and rails](equipment.md) for camera and light.
Select one winding of the two-sided mesh in the light pass, since the
opposite face has mirrored UVs. Integrate both families of 3.76 mm
strands after projecting their circular sections at the incident angle.
For example at normal incidence through a 25.4 mm opening the mean
interior coverage is `1 − (25.4 / 29.16)²`, about 24.1%. The mesh gauge
is an estimate. Posts are 75 mm on this line and 60 mm at the highway.
Projection is limited at grazing angles by the existing cosine floor of
0.02 and by the ends of each span.

Distribute fractional coverage across sixteen ranks fixed in the solar
chart. Every 4 × 4 group has one of each rank. Each 2 × 2 quadrant has
one from each quartile. This also spreads errors on smaller devices.
The existing depth resolve stores the fraction occupied by the upper
layer. The coarse map keeps its opaque prefix because solid mesh
triangles there would act as a wall. Very close receivers can resolve
the finite solar texels. Multiple overlapping blockers still share two
depths, and strand crossings use independent area fractions.

## Checks

Build with `make -f Makefile -f research/traveler/lab.mk build/survey-light build/traveler-probe`.
Run `build/survey-light` and inspect the road from
`build/traveler-probe crossing.png 13 3 1920 0 1 -65 -140 12 16 -25 52`.
All 1,209,600 common apron texels agreed exactly under Vulkan validation.
Repeat with the capture scale capped at 2 and 1 in `SunField::capture`.
All shared texels still agreed at each scale. In the ground and fence
crop x 341–1549, y 296–394, the mean code decrease compared with the
unshadowed 4 × 4 build was 2.14, 1.98 and 1.95 for scales 4, 2 and 1.
The latter two include changes from reduced sampling of other objects.
Both camera modes passed the [interactive path and free views](surfacing.md#native-comparison).

The solar atlas uses 3,573 pages, up from 3,361. Its height grows by
204 texels, adding 3.18 MiB at 4,080 pixels across with four bytes per
texel. The maximum dimensions and transient allocation are unchanged.
In paired ABBA tests on the Radeon 780M, two warm scene loads per
version averaged 1,156 and 1,161 ms. Two runs of 170 frames each
measured mean airport times of 1.596 and 1.629 ms, with GPU frame
medians averaging 6.216 and 6.194 ms. The timing runs used
F4 without readback at 1920 × 1080.

## Motion under the fence

Read the line nearest the threshold from the site file as in
[sightmarks](sightmarks.py). Project its top rail down the sun vector
to the [local terrain](aggregate.py). Over x −119 to +72 m at 303
points the mean horizontal distance is 6.03 m. Restrict the comparison
to −89 < x < 42 m. Project the strip between 10% and 90% of that
shadow length using [the measured poses](rollout.py) and round the
polygon to whole pixels. Retain the [land label](gaps.md), excluding
publisher graphics in the current and previous frame. Count temporal
error only where there is a previous frame. This tests where the
shadow should fall. It cannot isolate the ground through overlapping
wire or vegetation.

Across 1,704,906 samples in frames 0–239, RGB absolute error fell from
16.45 to 14.29 and the error in successive luma differences from
8.71 to 8.13. In frames 60–178 the respective changes were 15.74 to
13.51 and 5.93 to 5.59. The first eight seconds still show an average
+13.0 luma bias in the strip and +13.8 immediately behind it, between
−50% and +10%. Changing the wire diameter to hide that difference
would also alter its silhouette in free flight.

On the [graded field](verge.md) the complete 930-frame comparison gives
RGB 6.6698 → 6.6671 and temporal Y′ 3.1151 → 3.1137. Land gives
8.5031 → 8.4819 and 4.0440 → 4.0366. The 390-frame subset starts after
the main crossing. Its land RGB was effectively unchanged, 7.3364 →
7.3379.
