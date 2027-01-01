# Which mountain samples reach a zoom lens?

The Hoven view used to stop displacing the rock in the middle of the
cliff. At 4.91 km a 2.36° crop still has a centre pitch near 0.33 m per
pixel. The old upper limit of 2048 put the end of the joint field at
0.71 × 2.5 × 2048 m, just 3.64 km away. Enlarging the image magnified a
smooth host at that distance. The four-pixel split rule now follows the
focal length up to 4096. The primary surface, water reflection and rear
view receive the density selected by the actual draw. A retry in a full
patch buffer can reduce this value.

[Projected error and cluster selection](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf#page=63)
and [terrain tessellation in Frostbite](https://media.contentapi.ea.com/content/dam/eacom/frostbite/files/adaptive-terrain-tessellation.pdf#page=15)
motivate the dependence on projected pitch. This renderer has a particular
constraint. Adjacent cells share a continuously collapsing edge, and a
single cliff can have downward-facing triangles. A per-cell decision to
drop its folds would open cracks.

## Early visibility

[Column culling](https://www.researchgate.net/publication/248358913_Voxel_Column_Culling_Occlusion_Culling_For_Large_Terrain_Models)
suggests tracking a terrain horizon. Here the [CPU walk](../../engine/patches.cpp)
tracks 48 angular intervals in the frame of the dominant horizontal axis,
without reading back a depth buffer. At positive axial distance u, a ray
has fixed coordinates (v/u, z/u). Project the four corners of the
off-centre lens to bound these coordinates. Bank is already in its axes.

For a node of side S, the furthest horizontal distance and the camera
clearance bound the largest sample spacing s allowed by the parent split
test. Always allow 2.5 m. Use a transverse slice *inside* the node,
inset by two such intervals, the maximum horizontal slip and one metre.
Include the Earth's curvature at the far corner and a 17 m guard for
the signed 12-bit grade correction in 1/128 m units. Only columns
completely spanned by the slice acquire its lower bound. Keep that
bound together with its actual depth. An occludee has to be behind
every relevant slice and its entire upper envelope below each horizon.
Visiting a farther mountain first can lose opportunities but cannot
make that mountain hide a nearer one.

Use only primary or rear views above terrain, with positive axial
directions, a small near plane, the eye inside the map and at least
25 m of clearance. The conservative lower bound on terrain distance
also keeps the eye outside the displaced walls. Skip reflections, small
nodes and ordinary wide views. A retry at a lower density starts a fresh
walk, since a wider collapse changes the safe inset.

## Preserving fractures under pressure

The [strip stream](STREAM.md) contains compact links to three corners.
When one high-detail bin fills, continue reserving links at successively
lower levels, using the existing shared space at the bottom. Resolve
the budget *after* allocation. A filled bin forces the same maximum
grid on all its peers. Each additional descent from k to k−1 saves
3 × 4^(k−1) triangles on every affected link. Stop when all migrated
links fit their drawn level and the entire mesh fits four million
triangles.

Only the first index and index count change. The base vertex continues
addressing the original bin. Every vertex of the smaller dyadic grid
already lies on all finer grids, so the existing edge-snap shader still
works. Thread arrival order cannot choose a different edge. There is
no second dispatch, storage allocation or frame of feedback. The
full host fallback remains if even the link payload cannot fit, for
an unsupported cut with over 196 knots, and in the fixed light path
on overflow. Pressure can still change detail by a whole level.

At the Geiranger crag, 1.5° at 3840 × 2160, the uncapped frustum
asked for 5,006,753 triangles. Even after occlusion 66,574 links
landed in a 65,536-slot bin. The reduced grid emitted 1,335,083 triangles
with occlusion and 1,783,313 without. Both D32 buffers matched independent
draws with the maximum level fixed at 2 in both the splitter and vertex
shader. That check compared all 33,177,600 bytes per buffer.

## Reproduction

From the repository root with the usual dependencies and the
[Kartverket](../../assets/SOURCES.md) maps present, run

```sh
make -j2 -f Makefile -f research/outcrop/lab.mk build/telephoto
export EF3_OUTCROP=8
build/telephoto 1080 19
tools/validate build/telephoto 2160 5
tools/validate build/telephoto 1080 1 173
tools/validate build/telephoto 2160 1 35
```

[The probe](telephoto.cpp) alternates draw order and reads counters
and depth from separate untimed draws. The last argument replaces the
standard camera list with a deterministic sweep of altitude, pitch,
heading, roll, lens offset and zoom around each of the five sites.
The five viewpoints include comparisons to an
[Oldedalen panorama by Ximonic (Simo Räsänen)](https://commons.wikimedia.org/wiki/File:Oldedalen_from_Hoven,_Stryn,_Vestland,_Norway,_2025_May.jpg).
The Hoven angles are approximate. No reference pixels are in the game.

| Tests on Radeon 780M | Paired cuts | Frustum patches | With horizon | Different depth pixels | Host fallbacks |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1080p | 80 | 127892 | 108894 | 0 | 0 |
| 2160p | 95 | 320464 | 271243 | 0 | 0 |
| 1080p sweep | 865 | 364586 | 260970 | 0 | 0 |
| 2160p sweep | 175 | 103594 | 76198 | 0 | 0 |

All 80 and 95 standard cuts contained terrain. Of the sweeps,
267 and 55 contained terrain. Sky-only views check the no-draw path.
Among the 75 standard 1080p cuts above the activation threshold,
the sum of per-cut median GPU depth times fell from 52.13 to
45.97 ms. CPU recording grew from 6.66 to 8.47 ms in total. The
2.4° Hoven cut at the high limit retained all 481,659 triangles on the
near face, dropped from 2373 to 1269 patches and measured 1.55 to
1.25 ms of GPU time. These shared-machine runs measure the depth
pass alone. They do not predict whole-game frame rate.
