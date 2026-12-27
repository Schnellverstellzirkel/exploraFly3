# Static sunlight over a surveyed landscape

The scene is stationary except for the aircraft and its occupants. It has
one daylight direction. There is no reason to change a shadow map when
the pilot looks around. This constraint also makes the cache unsuitable
for moving casters or a changing sun without invalidation.

[Virtual shadow maps](https://dev.epicgames.com/documentation/unreal-engine/virtual-shadow-maps-in-unreal-engine)
and [compressed multiresolution hierarchies](https://harvest4d.org/wp-content/uploads/Harvest4D-M36-D8.31_r.pdf#page=34)
informed the sparse representation. For filtering we looked at
[percentage-closer soft shadows](https://developer.download.nvidia.com/shaderlibrary/docs/shadow_PCSS.pdf)
and [moments for translucent occluders](https://cg.cs.uni-bonn.de/publications/peters-2016-beyond).
We evaluated the design against specific simpler kernels in this engine.
No comparison across engines follows from this test.

## Two projections

1. Ground and vegetation share a 4096² D16 elevation field over 4608 m.
   For sun direction `L`, project to `q = p.xy − p.z L.xy / L.z`. Height
   along each ray increases toward the sun. For a receiving plane of
   normal `n`, the derivative is `dz/dq = −n.xy L.z / dot(n,L)`. Each
   gathered elevation is compared at its own receiver intersection.
   The low-angle projection preserves ground area but stretches shadows
   badly on upright walls.
2. Build a second chart perpendicular to the sun, rotated by atan(1/4).
   For a level eave this interleaves the heights of the sixteen samples
   in a 4×4 capture. Find the positive-facing receiving triangles and
   allocate only intersected pages, repeating with a larger pitch if
   necessary. Use the same height mesh, procedural buildings and tree
   shapes as the view passes. Clip each projected primitive to its own
   physical tile. The apron contains two extra texels on each side.
3. At the current 8 m page scale each output texel covers 12.5 cm.
   Capture at 3.125 cm into a temporary D16 strip, subtract the common
   vertical-wall slope and split the sixteen elevations at midrange.
   One 32-bit word holds the lower mean in 16 bits, the square root of
   the gap in 12 bits and the upper count in four bits. An unsplit
   distribution always has zero in the upper group. Devices with a
   smaller maximum image dimension use a 2×2 or single capture.
4. An apron copy makes each resident interior texel authoritative for
   adjacent pages. The consumer gathers four 2×2 sets around the
   receiver. It intersects the receiver plane at all sixteen positions
   and evaluates the two-layer visibility distribution. The weighted
   mean blocker distance estimates the projected solar disk. A compact
   radial kernel accounts for that disk and finite atlas resolution.
   The radius is capped by the apron. Multiple separated layers of
   foliage can be merged, and the far field remains coarser.

## Checks

```sh
make -f Makefile -f research/traveler/lab.mk build/survey-light build/traveler-probe
tools/validate build/survey-light
build/traveler-probe wall.png 0 6 1280 0 1 -140 -653 7 -122 -4 40
python3 research/traveler/wall.py wall.png
```

With the 2024 imagery and 2018 lidar pack, culling empty and back-facing
coverage reduced the detail cache from 3077 to 2530 pages, 55.0 to
45.5 MiB. The base depth field takes 32 MiB. Up to 33.9 MiB of temporary
depth storage is used at load. Only 161,057 clipped triangle references
and 56,691 clipped tree references were required. A warm 480-pixel probe
on the RTX 4060 Laptop took about 0.57 s including process start and
PNG output, against 0.52 s for the single projection.

The independent rasterizations of an overlapping apron disagreed in
2.4–2.7% of texels. The test integrates the absolute difference between
their cumulative elevation distributions. The shared copy makes all
865,792 edge comparisons agree on both tested GPUs (780M, RTX 4060 Laptop).
This compares neighbours within each device.

The 261-column wall check estimates the subpixel midpoint between local
plateaux and fits a straight edge. The first orthogonal chart gave 1.10 px
RMS error, a simple radial filter 1.01 px, and the rotated two-layer result
0.36 px. The horizontal-only projection had 0.07 px on this edge but broke
the small tree silhouette into disconnected stripes. Inspect both at the
same time. The metric alone cannot establish realism.

Three alternating 930-frame runs of each version on the RTX 4060 Laptop
at 1920×1080 with glasses gave a median of 732.5 FPS with the base
projection and 730.6 with both. This headless workload spends little time
close to buildings. A full-screen wall is substantially more expensive.
