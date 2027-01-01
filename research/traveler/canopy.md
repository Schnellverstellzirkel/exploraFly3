# Fitting woodland from laser returns

Source data come from [USGS 3DEP lidar](https://data.usgs.gov/datacatalog/data/USGS%3Ab7e353d2-325f-4fc6-8d95-01254705638a),
Texas Hurricane B1 2018. The sixteen tiles cover the KERV approach, adjacent
woods and much of the surrounding 4096 m square. Coverage ends at the survey
edges. The flight and the survey are from different years.

[Individual tree segmentation comparisons](https://www.sciencedirect.com/science/article/pii/S2666017226000349)
show the importance of point density and vegetation type. We also considered
[urban roof segmentation](https://www.isprs.org/resources/datasets/benchmarks/UrbanSemLab/results/papers/MON_remotesensing-06-03716c.pdf)
and [multispectral airborne laser segmentation](https://www.sciencedirect.com/science/article/pii/S0924271626001929).
The 138,902,931 returns include ground and water classes. Most above-ground
objects share an unclassified code. They lack individual tree labels.

## Method

1. Keep metre cells in runway space. Estimate the ground at the smallest
   supported scale under each object. Compare the spatial consistency of
   elevated returns with the number of pulses passing through the object.
   This distinguishes smooth opaque roofs from permeable foliage.
2. Reject isolated high returns. Seed an envelope from local maxima,
   fitting height, area and second moment to compatible nearby cells.
   An experimental height-dependent filter merged adjacent broad crowns.
   On an initial four-tile trial it reduced withheld coverage from 68.86%
   to 66.15%. The final solver keeps the simpler fixed seed kernel.
3. Fit overlapping crown caps against the measured upper surface. Each
   proposal competes at six radii. Intersecting a clearing costs more than
   undershooting an occupied cell. Aggregate the caps by maximum, then
   repeat twice on local peaks in unexplained height. This lets a large
   spreading tree have several lobes. The output count describes modelling
   primitives, not the number of botanical individuals.
4. Resolve conflicts with [built structures](#structures-and-openings).
   Clear stem positions against the [graded road network](roads.md).
5. Sort by page and pack XY, height and horizontal extent in eight bytes.
   Ground elevation is evaluated on the engine's live triangle surface.

## Reproduction

Use Python 3.12 with NumPy, SciPy, tifffile, laspy 2.7.0 and lazrs 0.9.0,
plus the zstd CLI, pyproj and pyshp 2.3.1. Use the [roads archive](roads.md) as `$roads_zip`. Download the [LAZ files](https://rockyweb.usgs.gov/vdelivery/Datasets/Staged/Elevation/LPC/Projects/TX_Hurricane_2018_D18_SUPPLEMENTAL_DRRA/TX_Hurricane_B1_2018/LAZ/)
named `USGS_LPC_TX_Hurricane_2018_D18_SUPPLEMENTAL_DRRA_14RMU`
followed by each identifier in `returns.TILES` and `.laz`. Keep the scans
and both caches outside the checkout. Use the four-band GeoTIFF in the
[USDA NAIP item for 20 August 2024](https://planetarycomputer.microsoft.com/api/stac/v1/collections/naip/items/tx_m_2909908_nw_14_060_20240820)
as `$naip_tile`.

```sh
python3 research/traveler/returns.py "$tiles" "$scratch/test" --check
python3 research/traveler/stand.py "$scratch/test" --check
python3 research/traveler/returns.py "$tiles" "$scratch/all"
python3 research/traveler/stand.py "$scratch/all"
for cache in "$scratch/test" "$scratch/all"
do
    python3 research/traveler/spectra.py "$naip_tile" "$cache"
    python3 research/traveler/routes.py "$cache" "$roads_zip"
done
python3 research/traveler/site.py "$scratch/test" --check
python3 research/traveler/site.py "$scratch/all" "$scratch/site.zst" "$scratch/stand.zst"
```

Withhold one in seven GPS timestamps before building the ground, roofs
and crowns. Every echo of a withheld pulse is withheld together. Evaluate
on cells with first returns between 2.4 and 40 m above ground outside a
three-cell roof buffer. An isolated open cell must be near ground with
no elevated test return within its surrounding 5×5 square.

| Method | Caps | Covered elevated cells | Height MAE | p90 | False open cover |
| --- | ---: | ---: | ---: | ---: | ---: |
| Initial fit | 58,772 | 66.745% | 2.532 m | 5.640 m | 0.085% |
| Constrained residual fit | 136,988 | 94.800% | 1.214 m | 2.910 m | 0.103% |
| Final site, quantized | 133,881 | 93.680% | 1.267 m | 3.042 m | 0.100% |

The test covers 1,419,889 elevated cells and 3,465,851 open cells. The extra
caps buy more coverage with a small increase in false positives. Some
withheld rays reached inside real crowns. Height error includes that
penetration. This tests geometric approximation within a site. It cannot
establish species accuracy, transfer to other sites, or rendered pixel parity.

## Structures and openings

After the original fit and [regrowth](regrowth.md), apply the
[measured hangar sections](hangar.md) and their local sky correction.
The survey counts below refer to the original fit.

[Airborne boundary extraction](https://www.mdpi.com/2073-445X/6/3/60)
motivates recovering isolated linear objects separately from roofs.
`linear.py` groups narrow elevated strips, accumulates direction votes,
refines each line by orthogonal least squares, splits gaps and checks
both width and height dispersion. This catches the 240 m fence across
the approach. Its scattered returns had seeded small false trees.

[Parallel edge constraints](https://www.mdpi.com/2072-4292/17/20/3498)
informed the common axes used for connected roof sections. Minimize
trimmed footprint area, recursively split unsupported corners and fit
each ridge to heights relative to local ground. A surveyed near-infrared
and red comparison rejects vegetation. Score all four walls against
open, sparsely vegetated ground to estimate the opening direction.
The surveys are six years apart. Neither measures the openings directly.

Tree centres are snapped to the final sixteenth of a metre before the
oriented clearance check. Constrain the full mesh envelope or remove the
lobe if the shrinkage would be too severe. Wall and road constraints cost
1.12 percentage points of measured crown coverage. On the full scan,
1,136 lobes conflict with roofs and another 801 with roadways. Minimum
wall clearance is 0.547 m and every surviving stem is at least 0.51 m
outside a fitted pavement edge. Branches may overhang streets.

Multiple laser echoes at an eave can resemble a crown.
[Vegetation classification using laser transmissivity](https://www.mdpi.com/2072-4292/18/15/2602)
informed the second check. Test a 7 m neighbourhood for penetration
and agreement with the near-infrared response before accepting foliage
beside a roof of comparable height. Reserve a usable door approach and
classify low opaque clusters on continuous hardstanding separately. This
rejects 1,131 additional probable eave echoes, 60 entrance conflicts and
178 objects on paved plots, some also coincident with roadways. Rebuild
the sky obstruction from the final quantized crown envelope. Otherwise
absent trees still dim the ground. The classifier can miss real vegetation
where land cover changed between the two acquisitions.

The full survey contains 134,370 lobes (958,769 bytes),
406 roof sections and eight fence spans (11,051 bytes). Uncompressed SHA-256

* Stand `3069b89c6542a3177ebc7242ae7b93a0681c94a14924b599c884746473934d50`
* Site `5deaa595049dfa4d90e5d49a21f628b0dc7c6e33308063315c5621a1c279c8be`

## Runtime

At startup each packed crown gets a root elevation from the same
[triangles](README.md#one-surface-for-sight-and-contact) used for visibility.
The GPU needs one 16-byte record per crown and one 16-byte enclosing sphere
per 128 contiguous records. The survey already has spatially coherent runs.
Reject a packet using a conservative bound on the same homogeneous clip
planes as the individual test, including projection jitter.

The selection pass projects the larger of horizontal radius and a third
of canopy height into pixels. Zoom and render resolution both affect the
result. Each selected pair shares complementary coverage. Branches and
distant projections use the same light response and the same twelve
[measured-size procedural trees](../branches/README.md#forked-spreading-forms).
No track sample or approach time is involved in placement or selection.

### Stable ordering

Appending visible stems to indirect lists with atomics makes an exact
depth tie depend on scheduling. At the start of the approach, independently
replayed HDR frames disagreed at individual branch and atlas samples.
Instrumenting the winning primitive showed two different tree identifiers
at the same depth. A single sample can affect several pixels after optics.

The [multisplit](https://github.com/owensgroup/GpuMultisplit) and
[parallel sort](https://gpuopen.com/fidelityfx-parallel-sort/) approaches
suggest a stable split by destination. Here an input has at most two
destinations and its key space fits in six bits. Within a packet use
37 shared 128-bit masks and popcount the preceding bits in source order.
One word per crown holds both ranks, a class, a second-draw flag and an
11-bit transition. Only counts use an unordered global add. Scan packet
counts independently per destination, then scatter directly to the final
offsets. There is no subgroup width assumption or cross-workgroup wait.

[Multi-draw indirect](https://docs.vulkan.org/samples/latest/samples/performance/multi_draw_indirect/README.html)
uses the computed offsets as first instances. A device lacking either
indirect feature submits individual commands with a pushed bin index.
Both paths keep the lists on the GPU. The 888-byte header precedes
one rank and two possible outputs per tree, plus 37 words per packet.
For 134,370 crowns this takes 1,768,728 bytes per frame slot before
alignment. Reserving one slot per stem per level used 2,150,808 bytes.

```sh
make -f Makefile -f research/traveler/lab.mk build/survey-order build/traveler-probe build/fly
tools/validate build/survey-order
tools/validate build/survey-order fallback
tools/validate research/traveler/check-capture
```

The readback study checks every list for bounds, strict order, ownership
and complementary coverage. Across 207 poses at 0.55× to 64× magnification
it exercised all 37 lists and 10,443 transitions on the AMD 780M. A
double-precision projection of each crown agreed on 27,814,563 decisions.
It sets aside 27 cases at floating-point classification boundaries.
Both draw paths matched at 14 full-HD viewpoints. Repeating 13 subpixel
offsets four times each produced identical HDR on this device.

On the RTX 4060 Laptop the extra passes cost 4 microseconds in two
alternating 930-frame runs at 1920×1080 with glasses. Selection averaged
0.0213 ms versus 0.0173 ms originally. End-to-end GPU throughput was
686.9–687.0 versus 681.3–687.6 frames/s, excluding display and encoding.

## Inspecting a footprint

The probe also takes a free camera. Append X, Y, metres above the live
ground, heading, elevation and vertical field of view (degrees). The
following views cross the same barrier at different scales and look down
the access road beside the storage buildings.

```sh
make -f Makefile -f research/traveler/lab.mk build/traveler-probe
build/traveler-probe approach.png 0 6 1920 0 1 -50 -313 23 16 -4 25
build/traveler-probe wire.png 0 6 1920 0 1 0 -121 1.65 8 -2 39
build/traveler-probe road.png 0 6 1920 0 1 12 -661 46 -108 -23 40
```

The rasterizer integrates both diagonal wire families over the pixel
footprint, combines the post and rail coverage and blends in camera
radiance. Store total coverage in the existing HDR alpha channel so that
deferred terrain and sky can supply the uncovered background. An opaque
foreground still wins the usual depth test. This approximation neglects
the correlation of crossing wire families in very small footprints.
Overlapping meshes of different colors would require ordered blending.

For the common terrain and building light field, memory budget and
measured edge errors see the [sunlight study](sun.md).
