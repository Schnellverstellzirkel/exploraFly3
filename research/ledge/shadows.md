# Sunlight on the physical cliff

[cliff-rays](rays.cpp) uses the [near contact surface](README.md) with
32 intervals per displaced strip edge. It traces both the pixel centre
and the outgoing sunlight ray on the CPU. The camera test applies the
same Earth curvature as the depth pass, then reconstructs the receiver
on the original triangle using barycentric coordinates. Sunlight starts
there, in the unprojected terrain frame. The test removes the originating
triangle explicitly and retains every neighbour. A shadow blocker can be
outside the camera frustum.

Run from the repository root. Arguments match the terrain-only
`build/look` invocation, with a CSV path in place of the PNG. The
density and exposure slots have no effect on the physical surface.
Append a pixel step, maximum shadow distance and maximum camera
distance to override the defaults of about 7,800 samples, 30 m and
4,096 m. Angles are in degrees. The last two shots keep the camera
fixed while lowering the sun and changing its azimuth.

```sh
make -f Makefile -f research/ledge/lab.mk build/cliff-rays
build/cliff-rays /tmp/side0.csv 4610 5120 542 51.26 -43.3 0 193.1 51.4 40 1120 168 12 700 assets/olden.efh
build/cliff-rays /tmp/bank0.csv 4750 4920 535 -12.55 -17.78 0 193.1 51.4 40 1120 168 12 700 assets/olden.efh
build/cliff-rays /tmp/gully.csv 4956.3 3521.44 645.495 -10.3936 -5.19889 3.7876 193.1 51.4 13.5547 345 168 12 564 assets/olden.efh
build/cliff-rays /tmp/quarry.csv 6834.83131 5677.19712 642.43768 -9.84566 -15.65442 -2.56694 193.1 51.4 5.74508 940 168 8.6 553 assets/olden.efh
build/cliff-rays /tmp/wall50.csv 3081.481780365 3641.04363005 1008.22890728 -16.75 -14 0 193.1 51.4 50 1120 168 12 700 assets/olden.efh
build/cliff-rays /tmp/graze50.csv 3081.481780365 3641.04363005 1008.22890728 -16.75 -14 0 90 13 50 1120 168 12 700 assets/olden.efh
```

Columns `u,v` are zero-based pixel indices from the top left. `D` is
distance along the camera ray. The hit `x,y,z` is in metres relative
to the island centre, with absolute elevation. `nx,ny,nz` is the
geometric unit normal from the triangle winding. `cosine` is its dot
product with the direction to the sun. `blocker` is the first sunlight
intersection distance in metres or −1 for a clear local path. Exclude
camera misses, sea, backfaces, normals pointing away from the sun and
ambiguous hits within 1 cm or on the back of a blocker.

## Results

These measurements use the 10 m exposure grid, the three chart gains
listed in the depth study and the original Olden surveys.

| View | Pixel step | Median range, m | Clear | Blocked | Median blocker range, m |
| --- | ---: | ---: | ---: | ---: | ---: |
| side0 | 10 | 144.2 | 7710 | 17 | 5.31 |
| bank0 | 10 | 270.5 | 7730 | 72 | 3.61 |
| gully | 5 | 1721.2 | 7768 | 21 | 3.30 |
| quarry | 8 | 2279.5 | 6798 | 0 | — |
| wall50 | 10 | 51.9 | 7030 | 511 | 0.46 |
| graze50 | 10 | 49.1 | 3706 | 2022 | 15.59 |

At the high sun angle 180 of 511 wall blockers were within 25 cm of
the receiver. With grazing light 1,329 of 2,022 were farther than 10 m.
The probe rejected 15 sub-centimetre intersections in the first case
and 14 in the second. Replacing the separating-axis intersection test
with a Möller–Trumbore test gave the same 43,385 accepted pixels and
2,643 blocked rays. Both tests shared the mesh and spatial search.

A clear local ray can still be shaded by a distant ridge or a tree.
Use matching terrain depth when comparing with the renderer. The
contact mesh stays at full resolution while the visible mesh changes
with distance and zoom. This difference is especially relevant to
gully and quarry.

## Matching visible triangles

For direct pixel comparisons, append an outcrop pixel pitch after the
three sampling arguments. The [projected mesh](projected.hpp) uses
the specified density, selected patch spacing, displacement fade,
strip level, shared-edge rounding and parent-edge morph. It extends
the same geometry beyond the frustum to catch off-screen blockers.
It uses double precision for the chart samples and intersections.
Raster sample quantization and hardware texture filtering can still
change the visible triangle near seams or a silhouette.

```sh
build/cliff-rays /tmp/wall50-lod.csv 3081.481780365 3641.04363005 1008.22890728 -16.75 -14 0 193.1 51.4 50 1120 168 12 700 assets/olden.efh 10 30 4096 8
make -f Makefile -f research/ledge/lab.mk build/cliff-measure
for map in olden fjord; do
    EF3_OUTCROP=8 tools/validate build/cliff-measure capture "$map" "/tmp/$map-8.rays"
    build/cliff-measure compare "$map" "/tmp/$map-8.rays" 8
done
```

All 3,011 rays in the [depth study](README.md) hit the projected mesh.
The 95th percentile absolute range errors for the four combinations of
camera and region were 0.40–0.64 mm. The largest error was 3.29 mm
rounded up. That check covers 2–50 m camera distances.

| View | Clear | Blocked | Median blocker range, m |
| --- | ---: | ---: | ---: |
| side0 | 7714 | 14 | 9.92 |
| bank0 | 7727 | 75 | 3.71 |
| gully | 7794 | 3 | 14.56 |
| quarry | 6798 | 0 | — |
| wall50 | 7234 | 360 | 0.89 |
| graze50 | 3785 | 2022 | 16.08 |

The shadow totals can conceal different receivers. For example, among
7,438 wall50 pixels accepted in both tests, 294 were blocked on both
meshes, 164 only on the physical mesh and 20 only on the projected
mesh. Comparing just those rays isolates the effect of geometry
selection before testing the shadow raster itself.
