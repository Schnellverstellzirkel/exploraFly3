# Mixed Norwegian stands

The [hillside comparison](stands.md) exposed two more problems. Even at
16 m spacing the species mixture barely changed from stand to stand, and
the parallax filter was expensive at telephoto focal lengths. These checks
use the two Norwegian maps and vegetation files at `ffa821d`.

## Where the variation went

The old broadleaf prior rose from 65/256 to 170/256 if the packed radius
exceeded twice the packed height. In metres this requires R/H > .375.
Just 1.7% of the stems in the broadleaf-dominated part of the Olden survey
window passed that test. Even pine and spruce stands had roughly the same
26% broadleaf fraction. The old rule also used the shape seed on every
128 m page without a regional species field.

[NIBIO's January 2026 sheet](https://www.nibio.no/_/media%3Aattachment/default/b1351797-d448-4a67-b099-961efaa6bf80%3A291c1525e62f228321bd138a928b2d32/SR16_produktark_v30jan2026.pdf)
defines the three 16 m SR16R classes. The
[Norwegian inventory study](https://arxiv.org/abs/2004.07503) defines
dominance primarily by timber volume. Individual species and local mixture
fractions remain estimates. [Map validation across scales](https://www.silvafennica.fi/article/24061)
also cautions against interpreting one raster cell as a surveyed stand.

* [Pack the original county rasters](species.py) with
  `python3 research/branches/atlas/species.py`. The packed 2-bit codes
  use 3.14 MiB in CPU memory and about 400 KiB compressed. I checked the
  2 × 2560² interior classes against NIBIO's map view on the native grid,
  centred on (396992, 6879200) and (379200, 6844992) in EPSG:25832.
  Both agreed exactly. See [source and credit](../../../assets/SOURCES.md#norwegian-tree-composition).
* Page generation uses a fixed random draw from the four surrounding
  classes. The half-cell shifts are 8 m east in Geiranger and 8 m north
  in Olden. Class-dependent mixture priors favour spruce in tall slender
  stems. Missing cells retain a broadleaf-rich mixed prior. Centre-bin
  counts over each island give the following dominant fractions. This
  checks how the renderer interprets its input, without independently
  validating the map.

| Map and renderer | Spruce in spruce | Pine in pine | Broadleaf in broadleaf |
|---|---:|---:|---:|
| Geiranger before | .368 | .366 | .266 |
| Geiranger revised | .659 | .609 | .875 |
| Olden before | .369 | .366 | .266 |
| Olden revised | .695 | .623 | .872 |

The continuous stand beneath and beyond the crown meshes uses approximate
fractions weighted by squared radius, grouped by elevation, cover and
brightness. An alternate map sharing Geiranger's terrain slot inherits
that prior. No extra texture, pass or draw is required. The packed stem
uses two free nibbles in its coordinate word. Every pass reconstructs the
same centre, including roots, shadows and close shoots. The full page test
checked all 19,176,772 Olden and 20,042,945 Geiranger records, including
552,391 measured stems. No roots moved. Some regularity in inferred spacing
remains, especially at the top of the forest.

## Shape and light

[Subarctic birch growth forms](https://pmc.ncbi.nlm.nih.gov/articles/PMC4242221/)
and [self-pruning in different neighbourhoods](https://besjournals.onlinelibrary.wiley.com/doi/10.1111/1365-2435.70116)
motivated competing forks of unequal height, each with a local crown.
The four templates remain synthetic. The [European birch atlas](https://forest.jrc.ec.europa.eu/media/atlas/Betula_spp.pdf)
describes the brown to white transition. [Juola et al.](https://silvafennica.fi/article/10331)
show bark variation with position. I model bark maturity by local stem
radius along the existing taper, smoothly interpolating from 3 to 9.5 cm.
These radii are modelling choices. The juvenile factor .225 is the measured
limb to stem green ratio. In a 406 × 236 crop at (680, 209) of the 22°
slope below, the 99.9th percentile of display luma fell from 226 to 158
after accounting for juvenile bark. The original value was 189.

The [optical study](../../botanics/README.md) provides the clump spectra
and leaf area L. Following the [recollision model](https://besjournals.onlinelibrary.wiley.com/doi/10.1111/2041-210X.14402)
and [diffuse interception estimate](https://rami-benchmark.jrc.ec.europa.eu/_www/RAMI4ATM/workshop/pdf/Hovi_Schraik.pdf#page=13),
use `p = 1 - 2 integral(u (1-exp(-.5 L/u)), u=0..1) / L`.
Spruce, pine and birch give .753, .577 and .700. The mean RGB return
`1/(1-p (R+T))` across those three stands is 1.124, 1.161, 1.061. This is
a low-order approximation for explicit trees. The continuous stand already
includes scattered light. The atlas gain also affects unresolved bark.

The local colour term uses ln(B03/B04) of the 26 July 2018 Sentinel-2
scene, keeping the terrain's 10 m registration. For 816,384 high-cover
samples the fit below reduces in-sample standard deviation from .172 to
.140. Pooling class effects and centring on the measured stand ratio
.0322/.0181 gives an intercept near −.017 at index 13, cover 12 and value
4. Two bits encode the cover-weighted residual, four the brightness
deviation. A stable stem perturbation approximates the remaining spread.
This also includes shadow and mixed ground. The individual broadleaf
variation is a proxy informed by [birch provenance measurements](https://www.mdpi.com/2072-4292/12/17/2677).
Needle age contrast follows [the earlier estimate](stands.md).

With the original survey bands under `.cache/sentinel`, reproduce the fit
from the cross-products of the intercept, centred index, cover, value,
three class indicators and log band ratio.

```sh
make -s -j2 -f Makefile -f research/branches/atlas/lab.mk build/crown-pigment
build/crown-pigment > .cache/moments
python3 - <<'PY'
import numpy as np
x = np.loadtxt('.cache/moments')
b = np.linalg.solve(x[:-1, :-1], x[:-1, -1])
print(x[0, 0], b, np.sqrt((x[-1, -1] - b @ x[:-1, -1]) / x[0, 0]))
PY
```

## Projection and flight

[Epic's aggregate foliage](https://dev.epicgames.com/documentation/unreal-engine/nanite-foliage?lang=en-US)
preserves detail with near-pixel voxels. Here the existing
[directional atlas](https://dev.epicgames.com/documentation/unreal-engine/impostor-baker-plugin-in-unreal-engine)
already represents aggregate coverage. Keep the single-view stochastic
path for tiny projections. [Filtering after shading](https://research.nvidia.com/labs/rtr/publication/pharr2024stochtex/)
illustrates the noise tradeoff. For larger trees, estimate the footprint
once on the common camera-facing plane for the two parallax samples.
The depth/material texture uses one mip finer because it has half the
resolution. Blend levels continuously over the middle 44% of the interval
to limit bandwidth. The third, reprojected sample keeps its own gradient.

At 48 px height the isolated birch silhouette IoU against L0 rose from
.690 to .710, linear Y ratio .931 to .955. Spruce and pine IoU slipped
from .737 to .734 and .663 to .654. The same [motion crops and flow
metric](stands.md) give the following RMS divided by local edge contrast.

| View | 56196c0 | 118a3ce | ffa821d | Revised |
|---|---:|---:|---:|---:|
| Bank | .429 | .429 | .358 | .367 |
| Quarry | .276 | .278 | .259 | .261 |
| Gully | .273 | .274 | .294 | .305 |

A 72-frame sixfold zoom with analytic reprojection gave peak frame-mean
luma change .725 → .936 and mean absolute pixel error 2.45 → 2.65
in the central 720 × 460. Fine texture still flickers in motion.
In the original quarry crop, G−R percentiles 10/50/90 changed from
6/7/10 to 6/10/15. At (680, 176, 420, 456) on the bank, 2/4/6 became
0/4/11. Restricting G to (10,120), the corresponding Hoven shadow crop
in the [May 2025 photograph](https://commons.wikimedia.org/wiki/File:Oldedalen_from_Hoven,_Stryn,_Vestland,_Norway,_2025_May.jpg)
gave 7/18/27. The simulation remains warmer with less colour spread.
Illumination, season, lens and processing differ.

### Cost

Pooled GPU milliseconds on the Radeon 780M, two 48-frame passes per view
in alternating order, with the six warm-up frames excluded. The forest
column includes every forest timestamp. The frame includes readback. The
machine was shared and the gully timing difference is small.

| Camera | Atlas median | Forest median | Forest p95 | Frame median |
|---|---:|---:|---:|---:|
| 940 × 553 quarry | 2.23 → 1.67 | 2.23 → 1.67 | 2.68 → 2.14 | 4.68 → 4.01 |
| 1120 × 700 bank | 2.90 → 2.43 | 3.08 → 2.66 | 3.46 → 3.17 | 8.17 → 7.99 |
| 345 × 564 gully | .62 → .60 | .62 → .60 | .96 → .96 | 2.53 → 2.52 |
| 1920 × 1080 dense | 4.13 → 3.56 | 5.87 → 5.42 | 6.74 → 5.85 | 16.19 → 15.42 |

Page construction costs more CPU time. In three runs of `crown-pages packed`
prewarm went from 2.5 to 4.3 ms. The median time to fill a 4 km disk on
one worker rose from 26 to 35 ms in Olden and 50 to 62 ms in
Geiranger. The 128 m incremental shifts took .59 → .70 and .71 → .82 ms.
These are page loads, separate from the per-frame draw budget.

Use [the flight commands](stands.md#reproduce) for the routes. The optional
`EF3_OUTCROP=8` configuration gave a 1.63 ms median on the quarry.
I also checked both cliff configurations, the mapped close inspection
cameras and native 1920 × 1080 captures on routes 1 and 2 as in the
[hillside test](stands.md#comparisons-in-norway).

```sh
tools/validate build/look /tmp/slope.png 4710 5010 572 -8 -13 0 \
    193.1 51.4 22 1280 168 12 720 assets/olden.efh
EF3_OUTCROP=8 tools/validate build/crown-flight /dev/null quarry 48
```
