# Scheduling the cliff strips

On a steep cliff, a triangle on the 2.5 m terrain grid may span many
metres vertically. Adjacent triangles must agree on every knot of a
shared edge, including where the terrain is pinned. We changed how
[strips.comp](../../shaders/strips.comp) schedules this work and kept
the [contact triangulation](../../engine/contact.cliff.mesh.hpp) as an
independent reference.

## One path through the triangle

After promotion, let `ac` be the largest division count and
`end = ab + bc` the length of the other chain. Thus `end <= 2*ac`.
Start at A on the left and the first knot of AB on the right, with next
indices `i=1, j=2`. When `ac>1`, the first comparison
`i*end <= j*ac` always selects AC. That emits exactly the original
first triangle. Each subsequent step increments one index and leaves the
other unchanged. The loop counter is their sum. Each chain stops one knot
short of C until `(i,j)=(ac,end)`, when the left knot is exactly C.
If every count is one, this final state is also the initial state and we
emit ABC. The ordinary and fully pinned cases follow the same rule.

Choosing the edge before interpolation gives the compiler one insertion
path, including clipping, LOD, atomics and stores. Sorting and endpoint
evaluation still use the same direction along shared edges. A local
enumeration of all positive triples with `ab,bc <= ac` and
`ab+bc+ac <= 196` compared ordered vertex identifiers with the original
explicit first and last triangles. All 415,106 triples and 60,449,667
ordered triangles matched. The overflow guard precedes both traversals.

## Locality and occupancy

A group of 8 × 4 × 4 invocations still loads one 17 × 17 patch. Each
consecutive set of 32 invocations visits both triangles in each square of
a 4 × 4 block, then repeats one block north. Nearby slopes tend to have
similar loop lengths. Each invocation handles four triangles. This needs
only the existing shared-memory barrier and works independently of the
device subgroup width. Camera and sun views also share one call site for
the terrain height and joint support.

This follows the small spatial batches discussed by
[Unterguggenberger (2025)](https://www.cg.tuwien.ac.at/research/publications/2025/unterguggenberger-phdthesis/unterguggenberger-phdthesis-thesis.pdf#page=65)
and [AMD’s SIGGRAPH 2025 course](https://gpuopen.com/download/SIGGRAPH%202025%20-%20GPU%20Work%20Graphs.pdf#page=451)
while retaining Vulkan compute and indexed indirect draws. [NVIDIA’s
discussion of divergent control flow](https://developer.nvidia.com/blog/?p=93418)
motivated measuring the entire pass alongside compiler statistics.
[AMD’s occupancy guide](https://gpuopen.com/learn/occupancy-explained/)
explains how vector registers and group size limit active work.

| RADV Phoenix compute kernel | Code bytes | Instructions | Branches | VGPRs | Subgroups per SIMD |
| --- | ---: | ---: | ---: | ---: | ---: |
| Earlier elevation planes, 071bded | 34,352 | 6,677 | 272 | 72 | 14 |
| Equal intervals, 7cd905c | 33,288 | 6,411 | 248 | 72 | 14 |
| Same intervals, revised | 10,428 | 2,016 | 62 | 64 | 16 |

All three used 5,120 bytes of local data share with no register spills.
These are static [driver statistics](https://docs.mesa3d.org/envvars.html).
The original equal-interval kernel had the same register allocation as
the elevation-plane version. Increasing workgroup size from 128 to 256
gave similar whole-pass times and would require greater device limits.
Skipping a redundant displacement sample at the end of the vertex morph
made the paired scan slower, so the vertex stage stays unchanged.

## Verification

Run the two equal-interval revisions on one GPU with the same assets.
Use separate output paths and compare the scans with `cmp`.

```sh
make -f Makefile -f research/outcrop/lab.mk -f research/forest/lab.mk \
    build/outcrop-scan build/ridge-cost build/ridge-pass build/inspection build/cost
make -f Makefile -f research/ledge/lab.mk build/cliff-rays
tools/validate build/outcrop-scan /tmp/validated.d32
RADV_DEBUG=shaderstats,nocache MESA_SHADER_CACHE_DISABLE=true build/outcrop-scan /tmp/stats.d32
SCAN_SAMPLES=45 build/outcrop-scan /tmp/scan.d32
build/ridge-cost 80 1.5
build/cliff-rays /tmp/wall.csv 3081.481780365 3641.04363005 1008.22890728 \
    -16.75 -14 0 90 13 50 1120 168 12 700 assets/olden.efh 10 120 4096 8
tools/validate build/ridge-pass /tmp/wall.csv /tmp/visibility.f32 \
    3081.481780365 3641.04363005 1008.22890728 -16.75 -14 90 13 32
build/inspection /tmp/inspection 8 1280 relief
build/cost 1920 48 8 1 168
```

On an AMD Radeon 780M, run order was original, revised, revised,
original. Times in ms are means of the two runs per version. The scan
averages ten station medians, each after eight warmups. The light cache
averages five paths. Its first refresh includes all affected pages.

| GPU measurement | 7cd905c | Revised |
| --- | ---: | ---: |
| Full terrain scan | 1.413 | 1.095 |
| Strip preparation, separate profile | 0.524 | 0.226 |
| Light cache first refresh | 12.080 | 6.899 |
| Light cache per frame after warmup | 0.0139 | 0.0102 |
| Olden moving wall, depth | 1.140 | 0.990 |
| Olden moving wall, whole frame | 11.662 | 11.436 |
| Fjord cruise control, whole frame | 11.729 | 12.356 |

All ten scan stations improved. The separate profile used 35 samples
and extra GPU timestamps just before binding the cut pipeline and after
the finish dispatch and its dependency. Extra timestamps affect overlap,
so full scans use the stock binary. The moving test used a local copy
of `tests/cost.cpp` with the Olden camera and light from the `sun` run
in `ridge_cost.cpp`. Move the camera right by `24*(t-.5)` metres over
56 frames at 1920 × 1080 after eight warmups. The stock high Fjord
control dispatched zero strip groups and its cloud time alone varied by
0.42 ms. Shared-machine clock variation limits whole-frame conclusions.
Only RADV was tested.

All 23,592,960 depth samples matched byte for byte, with identical LOD
counts and no fallback. Repeating at `EF3_OUTCROP=2` triggered fallback
at every station and at 64 triggered none, again with identical depth.
The same scans through the rear and reflection draw paths also matched.
Against fixed level 4, both versions had zero holes and point-to-plane
errors of 10.68, 56.17 and 89.97 mm at p50, p95 and p99. All eight
shaded inspection views were byte-identical. So were the 1,688,832 pairs
of visibility and screen distance from `ridge-pass`, using 5,864 grazing
receivers at the 50 m wall, sun azimuth 90°, elevation 13°, nine motions
and 32 frames per motion. Vulkan synchronization validation passed on
the scan, the receiver replay and a 1080p route 1 cockpit capture.
The cockpit images matched. A route 2 chase control differed at 65
aircraft pixels. Repeats within one revision differed at 46 to 84 pixels
and a dispatch counter confirmed that this control never ran the kernel.
