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
uses imagery throughout melt season. [Satellite calibration of the LISFLOOD melt model](https://hess.copernicus.org/articles/30/1189/2026/hess-30-1189-2026.html)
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

## Routing cascades and wet shores

`assets/cascades.zst` derives downhill drainage segments from the packaged
`fjord.efh` and `olden.efh`, adapted from © Kartverket,
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See
[terrain sources and changes](../../assets/SOURCES.md). This is an inferred
network in the game's edited terrain. It does not record measured discharge
or promise that a specific named fall has the correct number of jets.

[Recent work linking raster and vector catchments](https://gmd.copernicus.org/articles/19/11419/2026/)
and [Hydrography90m](https://essd.copernicus.org/articles/14/4525/2022/)
informed the separation of catchment calculation from rendering. A priority
flood from the coast gives flats a spill path. Elsewhere route to the
steepest of eight neighbours. Accumulate contributing area in reverse order.
Keep stems above 0.4 km² with sufficiently large drops. Smooth along the
stem, join tributaries to its centre and use half-width
`min(5, 0.83 + 1.24 sqrt(area in km²))` metres as a hydraulic proxy. The
10 m source can divert streams at narrow ridges. Seasonal runoff and buried
pipes or culverts are unresolved.

There are 1,786 Fjord and 3,762 Olden segments. A single 512² RGBA8 layer
holds two 256² page tables above sparse records. Each occupied 160 m page
stores 36 candidate masks and eight words of 10 m canopy exclusions. A
segment packs two endpoints in eight bytes. The busiest pages have 18 and
31 entries, below the enforced 32-bit mask limit. The common empty page
costs one nearest fetch inside the qualifying land path. The hot loop visits
only set bits. The two maps together compress to 88,464 bytes and use
1,398,100 bytes with the shared array's mip chain. The CPU reuses the upload
decode to clear only the generated crown channel in 5,805 and 7,089 occupied
cells respectively. The measured Olden canopy footprint stays intact.

[Seasonal Geiranger jets](https://www.geirangerfjord.net/en/seven-sisters-waterfall/)
split and spread. [Jet breakup](https://ascelibrary.org/doi/10.1061/%28ASCE%29HY.1943-7900.0001188)
suggests treating dense water and airborne droplets separately. Fit on the
receiving face in 3D, relax height error on near-vertical sections and allow
a wider fan on inclined terraces. Wind displaces spray more than the core
while the dark wetted track stays attached. The veil is projected onto
the wall, with a 20 m cap. It cannot form a detached curtain in silhouette.
The two tests at the same instant below moved the bright right-hand patch
from 463.19 to 455.30 px horizontally. This is the x centroid weighted by
`max(gray − 185, 0)` in x 411–541, y 284–355.

For the receiving shore, use signed shore distance, wind shelter, open-water
reach and marine fraction from the water model. Fresh lakes get a narrower
wet edge. [Tar lichen](https://mhc.jncc.gov.uk/biotopes/jnccmncr00000352)
is confined to exposed marine rock. Elevation alone previously produced a
uniform stripe. This response describes wetting and growth, independent of
instantaneous individual wave crests.

## Cover, fractures and ripples

* **Skye** uses measured July vigour and brightness. Scottish half-metre
  LiDAR residuals vary heath, peat, short turf and eroded ledges within each
  20 m sample. Exposed rock follows gently dipping basalt joints. The
  [flowering period](https://botsoc.scot/2021/09/05/plant-of-the-week-6th-september-2021-heather-calluna-vulgaris-l-hull/)
  gives little support for broad violet slopes in the July survey. The game
  no longer stamps arbitrary purple patches and grazing rings across hills.
  See [Skye and pasture sources](../regions/README.md#skye). Contains
  modified Copernicus Sentinel data (2026) and public sector information
  licensed under the [OGL v3.0](https://www.nationalarchives.gov.uk/doc/open-government-licence/version/3/).
* **Ice and rock** use fixed directions, blending the two charts around
  the estimated fall line. Rotating world position by the per-pixel gradient
  shears a long fissure as the gradient changes. Cross-flow fractures and
  longitudinal debris now affect paired normal and light fields. The
  [crevassing study](https://agupubs.onlinelibrary.wiley.com/doi/10.1029/2024GL108206)
  and [Icelandic bare-ice analysis](https://www.frontiersin.org/journals/earth-science/articles/10.3389/feart.2026.2017949/abstract)
  motivate distinct controls on deformation and dirty ablation ice. The
  fall line is only a velocity proxy. Filter unresolved slope variance
  into roughness and use [snow angular response](https://www.mdpi.com/2072-4292/18/10/1619)
  and [suncup observations](https://tc.copernicus.org/articles/20/5653/2026/tc-20-5653-2026.html)
  to distinguish hollows from a uniformly bright diffuse cap. Use signed
  normals on crags, including downward faces. [Deformed tiling](https://onlinelibrary.wiley.com/doi/full/10.1111/cgf.70011)
  and [stochastic sample reuse](https://research.nvidia.com/labs/rtr/publication/wronski2025quadcomm/)
  informed the tradeoff. The implementation uses deterministic, explicit
  mip levels without a new history buffer.
* **Sand** again uses the existing [aeolian and dry-ground fields](../regions/README.md#sossusvlei).
  They were still loaded but unused in both comparison builds. A residual
  slope tile derived from [USGS 3DEP](https://www.sciencebase.gov/catalog/item/62171f45d34ec739b2dbf3c2)
  has a strong east-west component at 94–101 cycles per 512 m. Two reads
  offset by ±1.31 m suppress it while preserving phase. Gravity sorts chutes
  on slip faces. Stable windward sand carries the offline 14 cm impact-ripple
  field and weaker enlarged ridges. [Work on ripple fragility](https://arxiv.org/abs/2611.14739)
  is a preprint. The simulated pattern stays fixed during a flight.
  The clay field uses [Dry Ground 01](https://polyhaven.com/a/dry_ground_01)
  by Rob Tuytel, [CC0](https://creativecommons.org/publicdomain/zero/1.0/).

## Rebuilding and checking

Run from the root with a working Vulkan build. The atlas rebuilt byte for
byte with the local zstd encoder, SHA-256
`ca3a5fd014145a66e16193c34c3b8e6f704e25c26595c77fb9f819b7458682c6`.
After a zstd version change compare the uncompressed payload too.

```sh
mkdir -p .cache
make -f Makefile -f research/uplands/probe.mk -f research/resident/lab.mk \
  build/cascades build/uplands-probe build/uplands-mapping build/geology \
  build/crowns-pages build/forest-pages build/resident-survey build/resident-cover
build/cascades .cache/cascades-check.zst
cmp .cache/cascades-check.zst assets/cascades.zst
build/crowns-pages full
build/forest-pages
build/resident-cover assets/tafjord.efh assets/tafjord.veg
tools/validate build/resident-survey
tools/validate build/uplands-mapping
tools/validate build/geology
```

All nine atlas layouts matched every mip-zero texel, including mixed biomes
and the alternate survey path. The resident upload cases, 3,672 forest page
checks and full crown run passed. The material test retained its 192 surveyed
cases and added vertical, downward and nearly nadir cases. The original
group's RMS and motion error were .03378 and .01783. All 320 returned .02760
and .01472 with finite responses.

## Camera comparisons

The probe calls the game renderer with a 55° vertical field, automatic
exposure and a fixed sun. It warms 12 frames, then advances the camera at
120 Hz. Arguments after the region are local xyz metres, view heading and
pitch, solar heading and pitch in degrees, width, count, m/s, save interval,
then optional east and north wind. Negative z gives clearance. Use the same
probe source in each comparison checkout and rebuild each tree's shaders.
The flight capture used the normal game executable at 1920 × 1080.

```sh
build/fly --route 3 --mount fin --start 4 --single --size 1920x1080 --capture .cache/island.png
p=build/uplands-probe
$p .cache/storr skye 10960 -8920 485 335 -6 118 18 1536 32 125 8
$p .cache/tongue tundra 200 2580 744 185 -28 92.6 27.5 1536 32 125 8
$p .cache/firn fjord -7110 -5410 -10 15.6437 -22 180.64 55 960 28 11 8
$p .cache/icewall olden 1810 3980 -10 -48.9251 0 116.1 55 960 28 11 8
$p .cache/cliff fjord -7320 -5140 -10 156.9556 -4 322 55 960 28 11 8
$p .cache/falls fjord 3700 7610 135 344 9 170 34 1536 32 52 8
$p .cache/nearfalls fjord 3570 8150 128 344 0 170 34 1536 32 26 8
$p .cache/geir fjord -3330 9190 90 159.2 4 108.2 33 1536 32 125 8
$p .cache/plume fjord 3670 8175 65 321 -5 170 34 960 28 0 8
$p .cache/wind fjord 3670 8175 65 321 -5 170 34 960 28 0 8 -8 0
$p .cache/dune dunes -9300 -5210 348 16.8 -16 83 13.3 1536 32 125 8
$p .cache/ripple dunes -9300 -5210 -5 16.8 -42 83 13.3 960 28 8 8
$p .cache/sand dunes -9345 -5360 -21 16.8 -29 83 13.3 960 28 18 8
$p .cache/pan dunes 1450 -1640 530 182 -27 277 13.3 1536 32 125 8
python3 research/uplands/bands.py 1120 437 550 245 .cache/island.png
python3 research/uplands/bands.py 468 492 600 190 .cache/tongue/{0,8,16,24}.png
```

[Bands](bands.py) uses OpenCV display gray on unscaled crops. Report the
standard deviation of the residual to a 0.84 px Gaussian and the differences
between successive doubled sigmas, the last two scaled by √2. These bands
are sensitive to lighting and camera transfer. Coordinates are x y w h.
All candidate figures are for the isolated uplands work on `118a3ce` with
the shared marine helper, before final world integration.

| Crop | 56196c0 | 118a3ce | Candidate |
| --- | --- | --- | --- |
| island 1120 437 550 245 | .85 / .98 / 1.12 | 1.01 / 1.23 / 1.44 | 1.84 / 2.05 / 2.04 |
| storr 850 480 440 320 | 1.17 / 1.56 / 1.58 | 1.31 / 1.83 / 2.01 | 2.48 / 3.17 / 3.01 |
| tongue 468 492 600 190 | 1.55 / 2.18 / 2.33 | 1.78 / 2.56 / 2.85 | 3.88 / 4.46 / 4.14 |
| firn 180 272 600 190 | 1.40 / 2.01 / 2.09 | 1.77 / 2.61 / 2.73 | 4.08 / 5.80 / 6.08 |
| icewall, same | .43 / .46 / .80 | .47 / .55 / .91 | 1.62 / 2.46 / 3.16 |
| cliff, same | 5.80 / 8.68 / 9.30 | 5.80 / 8.68 / 9.30 | 6.22 / 9.18 / 9.73 |
| falls 555 260 327 485 | 4.93 / 7.01 / 8.33 | 4.90 / 6.91 / 8.25 | 5.47 / 7.89 / 10.47 |
| dune 277 518 520 156 | 2.06 / 1.37 / .50 | 2.07 / 1.37 / .50 | 1.12 / 1.03 / .69 |
| ripple 76 294 520 156 | .41 / .60 / 1.30 | .41 / .60 / 1.30 | 2.09 / 5.64 / 8.87 |

Reference stills are for local comparison only. Camera elevation, dates,
atmosphere and transfer functions vary. Their pixel sizes do not imply
matched distances.

| Reference and crop | Bands | Observation |
| --- | --- | --- |
| [Quiraing, Guillaume.R-B](https://commons.wikimedia.org/wiki/File:Quiraing_Isle_of_Skye.jpg), 3330 1590 550 240 | 2.07 / 3.11 / 4.21 | Green and brown patches follow breaks in grade. |
| [Skeiðarárjökull, Nicolamquin](https://commons.wikimedia.org/wiki/File:Vatnaj%C3%B6kull.JPG), 2090 1730 550 240 | 5.27 / 7.43 / 7.75 | Dirty ice is gray except at deep fractures. |
| [Suncups, Fig. 3](https://tc.copernicus.org/articles/20/5653/2026/tc-20-5653-2026-f03-web.png), 256 170 208 174 | 4.37 / 7.88 / 10.23 | Thin lit rims sit above deep hollows. |
| [Geiranger, Virtual-Pano](https://commons.wikimedia.org/wiki/File:0626_The_seven_sisters_-_De_syv_s%C3%B8strene_-_Geiranger_Fjord_water_falls_V-P.jpg), 1920 px wide, 500 1030 550 240 | 21.16 / 15.19 / 12.73 | Wet ledges break up bright streams. |
| [Dunes, Hp.Baumeler](https://commons.wikimedia.org/wiki/File:Dunes_in_Sossusvlei_aerial_view_(2015).jpg), 1920 px wide, 1220 393 350 116 | 4.37 / 3.65 / 2.86 | Regional ridges dominate the long view. |
| [Ripples, Daniel Kraft](https://commons.wikimedia.org/wiki/File:Sossusvlei_Dune_Rippled_cropped.jpg), 1920 px wide, 1100 565 550 146 | 20.45 / 19.59 / 12.41 | Branching and dark troughs vary across a slope. |

The share with R−G > 5 and G−B < 25 in the island crop went from .31% to
22.39% then .41%, compared with .70% in the Quiraing photo. This diagnostic
also captures brown mineral surfaces. Tongue RGB changed from 154/159/165
to 136/163/181 then 149/157/164, against 144/157/168 in the ice reference.
The strongest 0.1% of Fourier bins in the 0.10–0.45 cycles/px annulus carried
25.30%, 25.39% and 11.24% of dune residual power, versus 5.84% in the
aerial photo. Very low over ripples, the same measure fell from 71.61% to
50.07%. The near field is still more regular and softer than the reference.

### In motion

Track every sixth site with pyramidal Lucas–Kanade, a 19 px window,
four levels and a 0.65 px forward/backward tolerance. Average over frames
0, 8, 16, 24. For 30 Hz clips use 0, 2, 4, 6. Report accepted percentage,
median displacement in pixels and RMS gray residual after registration.
Residual includes changing specularity, flowing water and parallax. Low
contrast can make tracking fail even on static geometry.

| Crop | 56196c0 | 118a3ce | Candidate |
| --- | --- | --- | --- |
| storr | 99.81 / 4.80 / .90 | 100 / 4.81 / .98 | 100 / 4.82 / 1.49 |
| tongue | 93.52 / 20.67 / 2.90 | 98.58 / 20.66 / 2.93 | 95.35 / 20.69 / 3.33 |
| icewall | 12.22 / 22.59 / 1.79 | 18.06 / 23.65 / 1.87 | 78.67 / 28.35 / 3.48 |
| firn | 91.26 / 15.24 / 2.16 | 93.26 / 15.47 / 2.39 | 99.78 / 15.50 / 3.53 |
| falls | 99.63 / .75 / 3.52 | 99.57 / .74 / 3.45 | 99.90 / .74 / 3.72 |
| nearfalls 126 260 180 485 | 100 / 5.61 / 2.36 | 100 / 5.61 / 2.48 | 93.99 / 5.70 / 7.70 |
| dune | 24.20 / 10.25 / 1.19 | 24.26 / 10.27 / 1.19 | 70.97 / 9.83 / .86 |
| ripple | 15.74 / 38.72 / .97 | 15.80 / 38.67 / .98 | 58.74 / 42.24 / 2.75 |

[NASA Operation IceBridge](https://science.nasa.gov/svs/operation-icebridge-northern-greenland/),
`13472_Panasonic_2016_Airborne_LandIce_4K.webm`, 960 × 540, crop
680 240 280 240, returned 95.41 / 5.55 / 2.52.
[Eidfjord waterfall by Netha Hussain](https://commons.wikimedia.org/wiki/File:Eidfjord_waterfall.webm),
1280 × 720, crop 452 447 275 270, returned 95.72 / .63 / 4.31.
The close approach to a moving jet still gives the largest registration
error. The distance view and static rock around it remain trackable.

### Isolated GPU cost

Radeon 780M RADV land pass p50 milliseconds. Each row uses the resolution
and frame count above. Candidate p95 is included to expose variability.
These short serial runs exclude frame capture from the pass timestamp.
They cannot predict native RTX frame rate. Close active falls add cost.
The optional jointed-wall experiment at `EF3_OUTCROP=8` was measured
separately at 5.60 and 6.67 ms median for falls and nearfalls.

| Probe | 56196c0 | 118a3ce | Candidate | p95 |
| --- | ---: | ---: | ---: | ---: |
| storr | 2.26 | 3.21 | 2.98 | 3.01 |
| tongue | 3.17 | 4.22 | 3.71 | 3.81 |
| firn | 2.27 | 2.76 | 2.53 | 2.58 |
| icewall | 2.57 | 3.48 | 3.20 | 3.23 |
| cliff | 2.07 | 2.22 | 2.20 | 2.26 |
| falls | 4.30 | 5.21 | 5.42 | 5.67 |
| nearfalls | 5.43 | 6.19 | 6.49 | 6.63 |
| geir | 4.57 | 5.75 | 5.49 | 5.86 |
| dune | 3.32 | 3.58 | 2.79 | 2.87 |
| ripple | 2.28 | 2.31 | 1.54 | 1.55 |
| sand | 2.36 | 2.40 | 1.53 | 1.55 |
| pan | 5.25 | 5.32 | 3.25 | 3.26 |
