# Between the survey anchors

The Norwegian islands had a 10 m host surface. A 2.5 m lattice carried
roads and high-resolution ground in selected places. At the southern
Geiranger crag, zooming in made material variation visible long before
the surface normals agreed with the underlying rock. More triangles on
the same interpolant preserved that error.

## What we measured

The new layer uses the [Kartverket terrain model](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer)
under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See
[credits and modifications](../../assets/SOURCES.md). Sample spacing is
2.5 m. Original survey density, filtering and dates vary. We resample
the service using the same registration and coast warp as the original
[crag survey](README.md#resolving-an-outcrop-between-survey-vertices).

[ImplicitTerrainV2](https://arxiv.org/abs/2605.22556) uses adaptive
sampling and derivative supervision. [Random-access neural texture
compression](https://research.nvidia.com/labs/rtr/neural_texture_compression/)
motivates checking the actual cost of isolated queries. Flight adds a
constraint. A collision trace can visit a single cell out of order on
the CPU, while a render wave can visit many adjacent cells. Both have
to agree on a shared edge, even where an earthwork replaces one side.
The solution here learns two integer dictionaries offline and uses
the same direct indices in both paths. No inference runtime is needed.
The measurements below are local comparisons on our two Norwegian islands.

## Reconstruction

* [Prepare](bands.py) 512 × 512 cell blocks with 80 m of overlap on
  each side. Preserve the road and fine-survey pages. Skip cells
  touching a wet control, an earthwork anchor, ground at or below
  1.5 m or a registration discrepancy of at least 8 m. Reject extreme
  residuals at the remaining sites. Empty codes continue to use the
  previous surface.
* Subtract each fine export's own 10 m bilinear carrier. Add the
  residual to the game's anchors. The carrier and absolute elevations
  can differ between surveys. This separation keeps the existing
  shore, basin and road alignment.
* [Fit](dictionary.py) a three-sample edge dictionary and a nine-sample
  interior dictionary. Each region contributes 262,144 candidate cells
  before discarding the holdout. Seed 4708 selects examples in the
  remaining blocks. Reserve centres across logarithmic magnitude ranges
  and run 16 weighted Lloyd iterations. The squared distance includes
  0.65 times the sum of squared errors in within-vector first differences.
* [Assign](encode.py) each group its nearest feasible prototype.
  At a shared edge only the two endpoints constrain height. Inside a
  cell all four corners constrain it. Round both limits inward at the
  exact host phase, in units of 1/128 m. Search up to 60 candidates
  before falling back to zero displacement. Code 0 is absent. Code 1
  is a measured point on the unmodified bilinear carrier.
* Every vertex has one owner. A cell stores its south and west edges
  once plus the interior. Each 24-bit code packs 6 bits per edge and
  12 for the interior. Sixteen cells share one 40 m page. Its first
  eight words contain the low halves, the next four contain high
  bytes. The two assets carry identical 82,432-byte dictionaries. The
  runtime retains one copy. A tagged absolute word offset selects this
  encoding alongside the original raw pages.

Both coverage maps together contribute 1,313,290 pages. With the
existing roads, direct survey pages and directories the two-region
payload is 119,331,872 bytes. Repeated islands share that payload.
The compressed increments on disk total 63,542,609 bytes. A separate
cliff directory uploads directly after the payload without making a
third copy of the ground data.

## Validation

[Decode and check](bandcheck.py) all 20,864,178 supported cells,
including each of their fifteen new controls, against the height
envelopes. Hold out entire 5.12 km blocks by row-major block index
modulo five equal to two. The held region includes the southern crag.
The fit never sees those targets. The encoder still observes the
surface in those blocks and selects codes for it.

| Region | Held cells | Zero correction RMS | Coded RMS | 95th absolute error before → after |
|---|---:|---:|---:|---:|
| Geiranger | 2,199,322 | 0.730 m | 0.250 m | 1.195 → 0.344 m |
| Olden | 2,098,839 | 0.621 m | 0.208 m | 0.984 → 0.273 m |

Those scores use constrained residual targets. To include real host
error, [sample the runtime](band_grid.cpp) with and without the tagged
pages and [compare](compare_bands.py) against fresh 0.5 m exports at
six 720 m windows. These are separate exports of the same source
and share survey error. Height statistics omit the unchanged anchors.
Normal statistics use central differences on the 2.5 m lattice with
the outer three samples excluded. The last column also smooths both
grids by a 5 m Gaussian before comparing directions.

| Window | Median height error (m) | p95 height error (m) | Median normal error | Median smoothed error |
|---|---:|---:|---:|---:|
| Massif | 0.740 → 0.318 | 4.682 → 2.291 | 9.41° → 3.70° | 1.63° → 0.82° |
| Knoll | 0.612 → 0.283 | 3.368 → 1.542 | 9.60° → 3.84° | 1.77° → 0.88° |
| Slip | 0.177 → 0.062 | 0.993 → 0.464 | 3.88° → 1.14° | 0.57° → 0.26° |
| Esk | 0.035 → 0.034 | 0.270 → 0.214 | 0.38° → 0.37° | 0.11° → 0.11° |
| Overlook | 0.330 → 0.168 | 2.696 → 1.409 | 6.63° → 3.07° | 1.35° → 0.86° |
| Strand | 0.699 → 0.330 | 5.855 → 3.256 | 9.08° → 3.86° | 1.67° → 0.88° |

The Vulkan probe checks 131,072 positions on the two islands, an
empty tile and a repeated tile. Maximum CPU/GPU differences on the
Radeon 780M were 0.000257 m in elevation and 0.000469 in slope.
No probe escaped its host range. These checks cover the height carrier.
Overhanging geometry has separate [contact checks](../outcrop/relief.md).
The vertical survey alone cannot identify cavities underneath ledges.

## Reproduction

Run at repository root after the [road input step](../lanes/README.md)
has produced both `.cache/lanes/*.base` files. Install NumPy, SciPy,
tifffile, imagecodecs, curl and the zstd CLI. The export service is mutable.
The sampler caches its source rasters in `.cache/relief/bands`. Use the
packaged assets to compare the precise game version.

```sh
make build/coast
python3 research/geology/bands.py
python3 research/geology/dictionary.py
python3 research/geology/encode.py
python3 research/geology/bandcheck.py
python3 research/geology/bandcheck.py --assets assets
make -f Makefile -f research/geology/detail.mk build/band-grid build/grades
python3 research/geology/compare_bands.py
tools/validate build/grades
make -f Makefile -f research/geology/wall.mk build/wall-pass
build/wall-pass 72 1080
```

The timing route sweeps laterally at five ranges, with 18 warm frames
after each cut. The optional third argument writes one image per
range. Omit it for timing. Performance depends on active vegetation,
the screen footprint, hardware and the terrain material as well as
these height queries. Record the revision and the full frame alongside
the land and depth stages.
