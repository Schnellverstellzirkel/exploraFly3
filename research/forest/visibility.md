# Visibility before branch lighting

We compared the forward path with two kinds of deferral. In
[Horizon Forbidden West](https://www.gdcvault.com/play/1027553/Adventures-with-Deferr)
foliage motivates a deferred texturing pass. A
[visibility buffer](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf#page=24)
can defer even more material work. Here the texture containing the mask
also contains the colour. Fetching it again or reconstructing a windblown
twig after the depth test would duplicate work.

The branch pass samples the mask, computes beam and diffuse response and
writes six material coefficients to the existing HDR attachment. The
ordinary depth attachment resolves competing branches. Terrain and
atmospheric lighting now run only for the winning surface. Full trees
outside the close mesh range keep their precomputed angular projections.
The two passes use the same camera and instance stream.

## Storage

* Use square-root R10 G10 B9 for each coefficient triple in [0,1].
  Maximum absolute quantization error in linear light is below 1/511
  before applying the illuminant. Each 29-bit word splits into 15 and
  14 bits. Map the first 14 bits of each half to the interval of
  normal binary16 encodings 0x0400 through 0x43ff. The spare sign of
  the first half carries the fifteenth bit. No subnormal, infinite or
  NaN encoding passes through the colour unit.
* Zero alpha means no geometry has claimed this pixel, negative alpha
  belongs to the aircraft, positive alpha selects a branch. The classifier
  excludes both kinds of solid hits from the four background queues.
  Each nonempty foreground tile has its own 64-bit lane mask. Both
  passes preserve inactive lanes, including on partial tiles at the edge.
  After the lighting pass, alpha returns to the ordinary axial depth
  contract before the optics pipeline reads it.
* A tile belongs to at most one background bin. The sky and water lists
  grow from opposite ends of one allocation, terrain and mixed from the
  ends of a second. A third allocation fits all the branch tiles, even if
  a single pixel in every tile sees foliage. At the standard reserve of
  138,240 tiles, two in-flight sets of records fell from 13,271,040 to
  9,953,280 bytes. Counter buffers grow by up to 256 bytes per set with
  the usual alignment. No new full-resolution attachment.

## Tests

Use [the 19 fixed views](shoots.md) with 8 measured frames at width 1920
and the resident resize round-trip. In an AMD 780M comparison of the
forward and deferred passes with identical original geometry, the mean
per-pixel maximum absolute channel difference was 0.0744 code values.
319 of 43,009,920 pixels differed by more than two levels. In the farm
view, 232 became four when only the building shadow pass was disabled
for both variants. The new order gives that pass the actual branch depth.
The distant Olden image was byte-identical.

On a laptop RTX 4060 we ran the 12 close views in ABBA order, 84 measured
frames each. The mean of their per-view GPU medians was 3.69/3.74 ms
before and 3.16/2.99 ms after. There was substantial run-to-run variance.
The effect is largest when branches hide a large share of the terrain.
At 1920×1080 on the moving cockpit route 7, 480 measured frames, overall
throughput overlapped at 208/205 and 205/205 FPS. The combined land and
forest stages were 1.70/1.69 and 1.74/1.72 ms on that route. These results
apply to the lighting order in isolation, before adding shoot detail.
