# Fitting woodland from laser returns

Source data come from [USGS 3DEP lidar](https://data.usgs.gov/datacatalog/data/USGS%3Ab7e353d2-325f-4fc6-8d95-01254705638a),
Texas Hurricane B1 2018. The eleven tiles cover the KERV approach, adjacent
woods and much of the surrounding 4096 m square. Coverage ends at the survey
edges. The flight and the survey are from different years.

[Individual tree segmentation comparisons](https://www.sciencedirect.com/science/article/pii/S2666017226000349)
show the importance of point density and vegetation type. We also considered
[urban roof segmentation](https://www.isprs.org/resources/datasets/benchmarks/UrbanSemLab/results/papers/MON_remotesensing-06-03716c.pdf)
and [multispectral airborne laser segmentation](https://www.sciencedirect.com/science/article/pii/S0924271626001929).
The 96,216,037 returns include ground and water classes. Most above-ground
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
4. Sort by page and pack XY, height and horizontal extent in eight bytes.
   Ground elevation is evaluated on the engine's live triangle surface.

## Reproduction

Use Python 3.12 with NumPy, SciPy, tifffile, laspy 2.7.0 and lazrs 0.9.0,
plus the zstd CLI. Download the [LAZ files](https://rockyweb.usgs.gov/vdelivery/Datasets/Staged/Elevation/LPC/Projects/TX_Hurricane_2018_D18_SUPPLEMENTAL_DRRA/TX_Hurricane_B1_2018/LAZ/)
named `USGS_LPC_TX_Hurricane_2018_D18_SUPPLEMENTAL_DRRA_14RMU`
followed by each identifier in `returns.TILES` and `.laz`. Keep the scans
and both caches outside the checkout.

```sh
python3 research/traveler/returns.py "$tiles" "$scratch/test" --check
python3 research/traveler/stand.py "$scratch/test" --check
python3 research/traveler/returns.py "$tiles" "$scratch/all"
python3 research/traveler/stand.py "$scratch/all" --output "$scratch/stand.zst"
```

Withhold one in seven GPS timestamps before building the ground, roofs
and crowns. Every echo of a withheld pulse is withheld together. Evaluate
on cells with first returns between 2.4 and 40 m above ground outside a
three-cell roof buffer. An isolated open cell must be near ground with
no elevated test return within its surrounding 5×5 square.

| Method | Caps | Covered elevated cells | Height MAE | p90 | False open cover |
| --- | ---: | ---: | ---: | ---: | ---: |
| Initial fit | 54,876 | 66.847% | 2.542 m | 5.670 m | 0.085% |
| Constrained residual fit | 128,215 | 94.810% | 1.221 m | 2.925 m | 0.104% |

The test covers 1,332,871 elevated cells and 3,305,552 open cells. The extra
caps buy more coverage with a small increase in false positives. Some
withheld rays reached inside real crowns. Height error includes that
penetration. This tests geometric approximation within a site. It cannot
establish species accuracy, transfer to other sites, or rendered pixel parity.

The complete survey gives 128,866 caps in 920,394 bytes. Its uncompressed
SHA-256 is `7d2f46a19988bc26ff78c3ee9a8d6a83a6588eb276188037808ee60c9e2c5562`.

## Runtime

At startup each packed crown gets a root elevation from the same
[triangles](README.md#one-surface-for-sight-and-contact) used for visibility.
The GPU needs one 16-byte record per crown. [Multi-draw indirect](https://docs.vulkan.org/samples/latest/samples/performance/multi_draw_indirect/README.html)
allows the renderer to submit a compacted list without a readback. The
number of stems belonging to each model is already known when loading.
Reserve exactly that many entries per model per level, plus one distant
slot per stem. Even if every tree becomes visible, a bin cannot overflow.
A frame slot contains an 888-byte command header and 16 bytes of index
and coverage capacity per tree. A device lacking either indirect feature
uses the same compute lists with separate commands and a pushed offset.

The selection pass projects the larger of horizontal radius and a third
of canopy height into pixels. Zoom and render resolution both affect the
result. Each selected pair shares complementary coverage. Branches and
distant projections use the same light response and the same twelve
[measured-size procedural trees](../branches/README.md#forked-spreading-forms).
No track sample or approach time is involved in placement or selection.

`tools/validate research/traveler/check-capture` compares the two submission
modes over the opening woods. The AMD 780M and RTX 4060 Laptop both returned
identical pixels within each device. In two 930-frame 1920×1080 runs on
the latter, compute selection averaged 0.017 ms and the two vegetation
draws together averaged 0.192–0.194 ms. Measure again after lighting and
visibility changes. This test excludes display and video output.
