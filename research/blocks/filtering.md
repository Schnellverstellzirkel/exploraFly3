# Grazing views of loose stones

The [first block study](README.md) ends at cda8332. This follow-up holds
its geometry, light and camera fixed and compares it with ceb55b2. The
root in this study predates subsequent changes to terrain placement.

## Converging streaks

The 41° heath camera sees 23.6 × 6.8 mm of facet 10 in a pixel near its
centre. One mip selected for the longer direction erased much of the
crosswise texture. The side view is more extreme at 59.7 × 7.8 mm.

[AMD's 2026 footprint analysis](https://gpuopen.com/learn/af-ntc-anisotropic-filtering-research/)
describes sampling along the long axis and choosing resolution across it.
I used this geometry with the existing trilinear atlases. Two symmetric
points a quarter pixel either side of centre give a repeatable estimate
in motion. [Wronski et al.](https://research.nvidia.com/labs/rtr/publication/wronski2025quadcomm/)
explore stochastic filtering and sharing samples within a quad. Here one
pixel can touch a different chip or a different material frame from its
neighbour, so the two taps stay within the same clast frame.

The principal direction comes from the two derivatives of clast position.
The short dimension is the area divided by the long dimension. Limit the
filter ratio to three and fade back to the original sampling as the
diameter falls from 143 to 37 pixels. Transport both taps through the
fabric and grain transforms. Combine slopes as [surface gradients](https://jcgt.org/published/0009/03/04/)
before normalisation. The shared footprint can differ from the individual
triplanar footprints, especially on the steepest cuts.

The reference is the original scene at 3360 × 2100, area averaged in
display space to 1120 × 700. Camera filtering and material LOD also change
with resolution. [sampling.py](sampling.py) removes four pixels around
each projected face and reports grayscale RMS error and the ratio of
principal Sobel gradient strengths.

| Pose and face | Pixel axes, mm | RMS before → after | Gradient ratio before → after | Reference ratio |
| --- | ---: | ---: | ---: | ---: |
| Heath 10 | 23.6 × 6.8 | 15.41 → 3.55 | 3.41 → 2.58 | 2.58 |
| Side 11 | 59.7 × 7.8 | 14.27 → 2.79 | 9.79 → 6.30 | 6.46 |
| End 5 | 16.6 × 8.0 | 9.58 → 5.33 | 2.84 → 2.33 | 2.25 |
| End 13 | 8.3 × 7.3 | 7.12 → 7.17 | 1.45 → 1.45 | 1.42 |
| 17° view 10 | 9.4 × 2.7 | 8.23 → 3.49 | 3.20 → 2.50 | 2.53 |
| 7° view 5 | 67.5 × 1.2 | 13.89 → 3.22 | 23.58 → 15.18 | 19.93 |

The thin upper lip remains strongly directional even in the supersample.
The nearly front-facing end facet sees little change.
In the side crop from the [photo comparison](README.md#native-pictures-and-motion),
the strongest 0.1% of spatial frequencies now carry 4.45% of the measured
band power, down from 5.26%. The two Geiranger photos give 4.27% and
4.40%. The heath plane at 541 365 73 46 drops from 13.45% to 8.32%, near
the supersample's 8.36%. Native eye detail at one pixel is stronger than
in the photos, 10.6 versus 6.1 and 7.5 grayscale codes RMS. At this
location F4 gives 7.6. Scale, optics and light differ.

## Why the leading edge looked cut out

Separating the ambient cap from direct sunlight showed that the dark
polygon was the actual solar shadow. The sun was within 5° of the support
normal. The old ramp had a fixed width in *ray interval length*, which
varies rapidly along the inclined receiver. Doubling the projected quad
left this edge unchanged.

Following the [area-light visibility model](https://fileadmin.cs.lth.se/graphics/research/papers/soft2005/laine2005siggraph_paper.pdf),
approximate the visible fraction of the solar disc. Evaluate the signed
ray interval's derivatives before rejecting the block's own surface.
Lift the gradient to the receiver using the camera ray, then recover the
component perpendicular to sunlight. The interval stays constant when the
ray origin slides along the ray at a shadow boundary.

A box pixel contributes variance 1/12 per coordinate. The solar disc
contributes R²/4 with R equal to 0.00465 times the blocker distance. Propagate
both through the gradients, add unresolved relief and match the result
to a smoothstep ramp of half-width √(5 variance). [Ehlmann et al.](https://earthandplanetary.wordpress.com/wp-content/uploads/2014/01/ehlmann3.pdf)
show why roughness estimates depend on measurement scale. Fitting the
rendered slopes to height differences across the 3.16 m cleavage tile
gives 5.20 mm RMS. Using this spread at both the blocker and receiver is
a material approximation. It tapers to zero at contact.

A separate CPU check sampled 512 pixel positions and solar directions per
point, with independent material-height draws. It used the packed hull
on a tangent receiver. The test selects ray intervals within ten pixel
widths of zero, measured in clast space. Coverage
RMS fell from 0.148 to 0.027 on the heath, 0.056 to 0.017 from the side
and 0.269 to 0.039 in easterly sun. All seven poses improved. This checks
the footprint model, leaving real terrain curvature and depth jumps to
the renderer trials.

Tightening the self-rejection margin to the SNORM16 position bound plus
depth allowance removed most bright pinholes. Occasional single pixels
remain. A smaller margin produced self-shadow on the side and end faces.
The projected green fraction also accounts for the slope. The shadow's
28 × 5 patch at (634,480) changed from mean RGB (46,65,57) to (46,66,66).
Assuming a bare receiver everywhere gave (47,68,83).

## Motion and cost

The [tracking method and film reference](README.md#native-pictures-and-motion)
are unchanged. The film moves about 44 px per sample, so it remains
a qualitative check at a different speed. At the heath contact (566 439 132 64), 99.0% of eye tracks
survive versus 97.7% before, with 8.9 px travel and 3.18 versus 3.08
codes warped RMS. At 7° (431 338 254 127), 99.3% survive in both versions.
The additional detail raises residuals from 1.70 to 2.50. F4 over the
whole heath crop goes from 96.3% to 97.5% retained and 3.33 to 3.75 RMS.
Fast F4 talus remains difficult with about 30% retained in both versions.

The complete rocks stage measured on a Radeon 780M at 1120 × 700,
gave these median / 95th percentile times in microseconds. Each run
discarded eight warm-up frames before measuring 32 frames.

| Moving view | Before | After |
| --- | ---: | ---: |
| Eye heath | 139 / 142 | 158 / 162 |
| Eye side | 232 / 244 | 260 / 282 |
| Eye 7° | 700 / 724 | 875 / 907 |
| F4 heath | 141 / 146 | 160 / 166 |
| F4 talus | 378 / 392 | 389 / 400 |
| Eye near shore | 760 / 799 | 789 / 830 |
| Olden shrubs | 298 / 319 | 297 / 318 |

An explicit subtexel skip increased the 7° median to 895 µs. The retained
version adds no sampler, upload or per-instance bytes. Charted bank pieces
keep the existing material and contact width. The angled-light suite
retained 219 anchors over the camera nudge.

## Repeat the checks

Use the [study build and captures](README.md#reproduction) on both
revisions with this study directory. Keep the two output roots separate.
The following commands add motion and generate the oversampled reference
in the earlier checkout. Run the motion command on each revision.

```sh
R=research/blocks
D=.cache/blocks
mkdir -p "$D"/{glance,high}
awk '$1 ~ /^(s6|side|end|east|macro)$/ {$NF=($1=="macro"?.15:.9); print}' \
    "$R/vision.txt" > "$D/glance.txt"
tools/validate build/blocks "$D/glance" assets/fjord.efh "$D/glance.txt" eye move
python3 research/uplands/bands.py 566 439 132 64 "$D/glance"/s6-{0,8,16,24}.png
awk '$1 ~ /^(s6|side|end|close|macro)$/' "$R/vision.txt" > "$D/high.txt"
tools/validate build/blocks "$D/high" assets/fjord.efh "$D/high.txt" eye still 3
```

With the earlier output root in `BEFORE`, run in the new checkout with
NumPy, OpenCV and the zstd CLI available.

```sh
D=.cache/blocks
python3 research/blocks/sampling.py "$D/library.bin" "$BEFORE/high" "$BEFORE/eye" "$D/eye"
```
