# Mountain, island and desert surfaces

## Seasonal snow retention in Norway

The bright line in the lower Olden gully contains real seasonal snow in the
survey. A diagnostic render of `118a3ce` separated snow, waterfall foam and
specular return before lighting. The large bright patches followed the snow
mask. Of the 47 clear 10 m cells with June cover at least 10/15 in the test
rectangle, **all 47** have Sentinel scene class 11 (snow or ice) on July 1.
SWIR and class labels have a coarser native footprint. These neighbours
are correlated. The observation is compatible with a deep avalanche deposit,
but a single spectral sample cannot identify its origin.

The [NVE glacier service](https://www.nve.no/hydrology/glaciers/copernicus-glacier-service/glacier-surface-type-and-snow-line/)
uses imagery throughout melt season. [Recent Norwegian melt research](https://hess.copernicus.org/articles/30/1189/2026/hess-30-1189-2026.html)
and [work on depletion curves](https://onlinelibrary.wiley.com/doi/10.1002/hyp.70754)
motivated checking survival against a third observation. The shader estimates
area remaining under this survey's early-summer conditions. It cannot infer
snow depth, an avalanche or a new accumulation event.

[The previous estimator](../geology/README.md#4--mid-june-snow-persistence)
used a single linear logit. Keep its three dates and test against July 1
with slopes decoded from the shipped terrain. Estimate survival from June 8
cover, July 26 greenness and brightness, and elevation. The latter two dates
make this a retrospective interpolation. No weather forecast is implied.
Use a continuous, monotone piecewise linear logit with a plateau in valley
bottoms, weaker response once late greenness is clear, and extra weight on
dense June snow and persistent bright ice. The fitted probability multiplies
June cover. Interpolate **23%** towards that result for mid-June. A dry June
cell stays dry, and no cell gains snow over the June observation. Position,
slope and exposure affect spatial allocation separately.

From the game root, run `python3 research/uplands/survival.py --fetch` with
NumPy, SciPy, tifffile, curl and zstd. The optional switch fetches missing
COG ranges to `.cache/uplands/sentinel`. Each run checks a SHA-256 digest of
the decoded native clips. Contains modified Copernicus Sentinel data (2018).
See [32VLP](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2B_32VLP_20180701_1_L2A),
[32VMP](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2B_32VMP_20180701_1_L2A)
and the [data terms](https://dataspace.copernicus.eu/terms-and-conditions).
Elevation data adapted from © Kartverket, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

Repeat the July 1 green and SWIR fractional-cover estimate and clear classes
4, 5 and 11 from [melt.py](../geology/melt.py), above 400 m with positive
June code. Use every tenth qualifying Fjord sample and every twentieth Olden
sample in the two original 10.24 km windows for constrained least squares.
Three other windows informed the choice of breakpoints. Four additional
disjoint windows test the rounded coefficients. The Tafjord transfer check
uses the footprint in [bankview](../bankview/melt_test.py). All tests share
the same acquisition date and classification method. These are pixel errors
against a spectral estimate, with no independent measurement of snow mass.

| July 1 check | Cells | Observed | Previous | Revised | Previous RMS | Revised RMS |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Four held windows | 1,162,246 | .6213 | .6216 | .6316 | .1391 | .1319 |
| Below 850 m | 8,761 | .0584 | .0274 | .0619 | .1117 | .1058 |
| 1,350 m and up | 673,365 | .7927 | .7839 | .7954 | .1022 | .0943 |
| Tafjord | 454,953 | .3537 | .4105 | .4204 | .1831 | .1800 |
| Olden gully, diagnostic | 164 | .3931 | .1816 | .2125 | .2591 | .2387 |

RMS fell in each individual window. The overall mean is now about one
percentage point too high. Tafjord retains excess cover, and the low gully
still melts too aggressively in the July estimate. Starting from .4732 in
June, the game-season mean there changes only from .4061 to .4132. In a
350 × 515 central crop of the following fixed camera, changing the survival
function alone moved RGB by .034 code values on average. Large changes at
the rock boundary would therefore come from spatial allocation and shading.

```sh
build/look .cache/gully.png 4840 3980 900 -11 -14 0 193.1 51.4 31 952 168 12 880 assets/olden.efh
```
