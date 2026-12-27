# Branches against the light

In the [Chlorophyll camera ascent](https://youtu.be/VC_NUxbeA0E?t=160)
a leaf is visible against the sky, then its cluster, then a group of
whole trees. The developer describes [a continuous LOD system with
distant voxels and hybrid illumination](https://www.youtube.com/watch?v=uR5EvBWxN14)
and a [streamed aggregate per remote tile](https://www.youtube.com/watch?v=VC_NUxbeA0E).
These are architectural clues. The video does not give a reproducible
timing or the implementation. The trees, lighting and camera differ here.

Use a 7 s pullout in a 96 m × 96 m Olden survey window centred at
(5824, 3224) m. The detected crowns in this window have a mean height
of 14.19 m. Their projected disks sum to 1.41 times the land area,
including overlaps. Start among branches, clear the canopy over the lake,
then look back down along the slope. Inspect frames near 0.0, 0.4, 1.2
and 5.3 s. Camera path, exposure mode, light and orientation are independent
of the foliage representation under test.

```sh
make -f Makefile -f research/forest/lab.mk build/forest-orbit
tools/validate build/forest-orbit /tmp/cross.rgba 1920 48 crossing
ffplay -f rawvideo -video_size 1920x1080 -framerate 48 -pixel_format rgba /tmp/cross.rgba
```

A different view of the same problem is the lower-storey orbit described
in [ground.md](ground.md). Re-run both paths after a change. Check the
native pixel crops as well as the footage. The same apparent brightness
can result from a bright sparse crown or a dark opaque one.

## Reference methods

* [Nanite Foliage](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-foliage)
  shares repeated geometry through assemblies and switches to voxels
  when simplifying disconnected surfaces becomes inefficient.
* [Kuth et al.](https://coburggraphicslab.github.io/files/Kuth25RTG.pdf)
  use procedural GPU tree generation. Here only three species and four
  structural variants occur per region. We can amortise generation and
  sampling across all their occurrences.
* [Hybrid mesh and volume LOD](https://doi.org/10.1111/cgf.13138) and
  [VBF appearance filtering](https://cjsb.github.io/hpg2023/voxel-filtered-appearance.pdf)
  motivate measuring projected coverage and visibility separately, using
  the surfaces at the next finer level as ground truth. See also the
  [non-exponential model by Vicini et al.](https://rgl.s3.eu-central-1.amazonaws.com/media/papers/Vicini2021NonExponential.pdf)
  for the limitations of uniform extinction in a clumped medium.

## Downy birch

The supports and projected masks use the same curled triangles. Place
alternate leaf stalks along a leader and its laterals. Use nominal 31–50 mm
blades before crown scaling. [University College Cork](https://www.ucc.ie/en/tree-explorers/trees/a-z/betulapubescens/)
gives a range of 20–50 mm. The turned blades, asymmetric starved twigs and
occasional yellow leaves in [Hodnett's Oslo photograph](https://commons.wikimedia.org/wiki/File:Downy_Birch_(Betula_pubescens)_-_Oslo,_Norway_2020-09-02_(05).jpg)
are appearance references. The attachment count, curl and roll are estimates.

The two 240 × 400 mm templates contain 547 and 568 cm² of leaf blades
at reference size. Along the local normal those project to 385 and
406 cm² before overlap. Rasterize the triangles with four depth samples
per texel at startup. The measured union, including stems, covers 28.9%
and 30.8% of the full atlas cells. Each parent stamp inherits the openings
in its children. The existing coverage solve limits drift over the distant
mips. Use `build/forest-sprays` for the geometry and `build/branches 1 woodland`
for projected coverage.

## Distinguishing a real change in detail from a brightness jump

At a fixed observation point in a mixed stand, magnify the image six times
and return over seven seconds. Avoid a comparison of the same pixels
during zoom. They cover different rays. The integral of displayed luma
over each of 144 fixed angular rectangles can instead be evaluated at
fractional pixel edges. Take frame differences, and report a second set
with the median frame-wide step subtracted. This suppresses the response
of the light meter. The outbound/inbound discrepancy mixes temporal
reconstruction, exposure and changes in details.

```sh
tools/validate build/forest-orbit /tmp/zoom.rgba 960 40 zoom
python3 research/forest/zoom.py 960 /tmp/zoom.rgba
```

The test compares temporal behaviour at this location. A uniform green
card might score perfectly, so inspect real leaf geometry and coverage
in the fixed shots too.

## Projected shoot selection

Only the last stage of this experiment resolves individual birch leaves.
A socket refers to the first and last pairs of vertices of an existing
strip. Take the average of each pair as the axis endpoints. Recover
the physical width by dividing the sum of the two edge vectors by
the sum of their spans in atlas coordinates. Using the decoded positions
makes the attachment share the error of its parent, including the
per-tree correction for the sloping terrain.

The GPU classifies a maximum of 64 × 4,096 sockets from those near trees.
A histogram of projected blade sizes counts cost in units of 512 triangles,
rounded up per instance. At most 1,024 units fit in the frame. Accumulate
from large to small. If the next bin exceeds the remaining budget, exclude
it in its entirety. All invocations use the same cutoff, independently of
the order in which the first pass happened to discover a shoot. Only
visible candidates run the second pass. Its own dispatch size and the
indexed draw counts are built on the GPU. The working buffer is 2,589,328
bytes for the six slots, the two full-size scratch arrays and the header.

For a new shoot the first geometry is its projection onto the old strip.
For a two-triangle strip, let a,b be the left and right root vertices,
c,d the corresponding tip vertices and u,v the coordinates from left
to right and base to tip. Relative to the mean frame, the displacement is

    (a - b - c + d) / 4 × (2 |u + v - 1| - 1).

For two spans, use the offset of the middle row with a triangular weight
along v. Add the third dimension of the shoot as its physical features
resolve. Start with the parent's direct and diffuse response and introduce
directional leaf shading over the same interval. This is continuous
geometry within a fixed budget. It does not guarantee exact radiance
conservation or matching silhouettes when a curled leaf turns edge-on.

| 960 × 540, 40 Hz, adjusted local change in Y′ | p99 | Maximum |
|---|---:|---:|
| Projected strips only | 0.856 | 3.960 |
| Expand from a plane with full new lighting | 1.843 | 26.553 |
| Inherit direct and sky response | 0.973 | 9.619 |
| Also follow the parent crease | 0.931 | 4.007 |

An earlier trial with complementary stochastic tests left stippling
against water even after temporal resolve. Geometry replaces the parent
as a unit in the final version. These figures are from the AMD 780M.

The same run on an RTX 4060 Laptop GPU at 1280 × 720, 48 Hz gave
p99 0.534 → 0.580 and max 2.556 → 2.945. Cuts, faster motion,
other species and other terrain need separate checks.
