# Reconstructing the Olden meadows

The detailed lidar survey described here takes priority. A second layer
in `assets/olden.plots.meadow.zst` extends the valley past the surveyed
window using the same summer observations and agricultural map. It adapts
N50 Kartdata © Kartverket ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)),
accessed 2026-12-31. Contains modified Copernicus Sentinel data 2018.
The additional processing estimates managed areas, regrowth and mowing
along the valley. See the [reconstruction notes](../lowland/README.md)
in the source tree. Credits and terms below apply to both layers.

The lidar layer represents the part of the Oldedalen island where
a mapped field, a low surface in the airborne survey and usable spectral
observations overlap. It supplies **linear diffuse reflectance and area
coverage** to the same grass model used elsewhere. Vegetation detail,
normal perturbation, wind, sunlight, sky, shadows, atmospheric scattering
and exposure remain live. Camera and photograph data are confined to
inspection. The source data do not establish the harvest state or the
season of the photograph.

## What defines a field

The open [N50 product specification, p. 82](https://dokument.geonorge.no/produktspesifikasjoner/n50-kartdata/Versjon%20april%202023/produktspesifikasjon-n50-kartdata-versjon-april-2023.pdf#page=82)
describes the DyrketMark class. At this map scale, small adjoining
fields may be merged. [Recent sub-parcel work](https://www.mdpi.com/2072-4292/15/1/181)
also finds that one agricultural polygon can include multiple management
units. The [Fields of Planet benchmark](https://arxiv.org/abs/2607.04449)
illustrates the boundary uncertainty of 10 m data. No parcel ground truth
is available here, so all inferred boundaries are approximate.

1. `contours.py` resolves the shared curves of 12 compound polygons, checks
   endpoint parity and retains 2,054 boundary segments in integer centimetres.
   A northing scan through each metre cell uses even-odd crossings, including
   holes. The survey is 4,096 m square with southwest corner E382000 N6846000
   in UTM zone 32. The island centre is E379200 N6845000.
2. `source.hpp` cuts the measured road corridors and the roof footprints
   plus a metre of clearance. Trails are left to the lane shader. These
   cuts prevent an agricultural estimate from spanning a building or road.
   `farming.hpp` downweights possible water, tall growth, steep ground and
   strong short-scale curvature using the 1 m DTM and DOM. The residual
   height is a coarse indicator. [Laser measurements in meadows](https://www.mdpi.com/2072-4292/6/9/8056)
   can be much smaller than the height of the actual grass.
3. Integrate the usable area in every 10 m sensor cell. Require at least
   55 m² in the same N50 polygon, valid visible bands and a minimum
   0.12 near-infrared reflectance. The surviving 6,720 sites form a graph
   with four-neighbour adjacency constrained by mapped obstacles and
   incompatible surfaces. A link's squared cost is the sum of squared
   differences in July 26 NIR, half-weighted NIR on each earlier date,
   one-eighth-weighted NDVI on each earlier date and capped mean surface
   excess. Only the two earlier dates contribute red measurements to the
   graph. The [Felzenszwalb–Huttenlocher criterion](https://www.cs.cornell.edu/~dph/papers/seg-ijcv.pdf#page=9)
   uses an internal edge maximum plus 0.28 divided by size. A second pass
   merges small components through remaining valid links. Retain groups
   of at least 12 samples, leaving 109 candidate management units.
4. Estimate each group's robust mean spectrum in linear RGB. Downweight
   mixed sites using coverage, NDVI and NIR. A second pass caps the
   influence of large colour residuals. Following the local linear model
   of [guided filtering](https://kaiminghe.github.io/publications/eccv10guidedfilter.pdf),
   predict the colour of each core from three dates of NIR and the two
   earlier NDVIs. Use an isotropic 40 m compact quadratic kernel, reject
   neighbours in other units, and include 1/16 of a sample at the group
   mean. Scale the earlier NIR by 1/2 and the NDVIs by 1/4. The centred
   normal equations share one five-dimensional factorization for all
   colour channels with ridge penalty 0.005² on the slopes.
5. For each usable metre cell, accumulate unobstructed estimates within
   15 m. Square the accumulated weights of competing groups to sharpen
   field transitions while preserving smooth interior changes. Fade low
   support and leave the survey smoothly over its outer 16–64 m. Integrate
   2 × 2 samples, premultiplying reflectance by estimated area before
   forming any coarser level. A 16-bit intermediate pyramid avoids feeding
   eight-bit quantization back into the next level. The alpha integral
   is an estimated *visible managed area*, smaller than the N50 polygons.

[Large-scale mowing detection](https://www.sciencedirect.com/science/article/pii/S0034425722002590)
requires substantially richer temporal observations. [Cultivation direction
extraction](https://www.mdpi.com/2073-445X/10/11/1279) also has difficulty
with grass. These sources do not support inferring tramline direction,
exact cutting dates or individual crop varieties in this survey.

## Registration, season and illumination

The three Sentinel-2 L2A acquisitions cover tile 32VLP on relative orbit
137 in 2018. Their 10 m samples are area observations on a grid with
upper-left origin E300000 N6900000. In this small survey the game treats
the WGS84 and ETRS89 UTM 32 grids as coincident. The Earth Search items
report `earthsearch:boa_offset_applied`. Divide the stored integers by
10,000 once. The [offset metadata issue](https://github.com/Element84/earth-search/issues/71)
matters for dark targets. In all three passes the median B08 code over
open water was 1.

`registration.cpp` tests 5,407 shore sites using an integral of low ground
from the lidar and the NIR water contrast. At 16 m aperture, the best
integer offsets for the terrain relative to each sensor grid were
(+2, −2), (+1, 0), (−1, −1) m. Peak correlations were 0.549, 0.550,
0.555 versus 0.533, 0.550, 0.554 without adjustment. The lake footprints
are sensitive to water level, terrain errors and vegetation, so the
importer retains the published grid coordinates.

`weather.cpp` and `weather.py` audit 5,224 clean sites with a retained
management unit. The table shows median optical thickness, median NDVI
and mean linear RGB. These locations passed the July spectral criteria
and may favour July growth.

| Earth Search item | AOT | NDVI | R | G | B |
|---|---:|---:|---:|---:|---:|
| [June 6 S2A](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2A_32VLP_20180606_1_L2A) | .125 | .796 | .07848 | .07659 | .04152 |
| [July 1 S2B](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2B_32VLP_20180701_1_L2A) | .106 | .815 | .06133 | .06794 | .03329 |
| [July 26 S2A](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2A_32VLP_20180726_1_L2A) | .090 | .915 | .04743 | .05485 | .01828 |

The last acquisition matches the wider [ground survey](../../assets/SOURCES.md)
and provides the displayed colour. Its quality map classified 5,200
sites as vegetation, 19 as bare ground and five as dark features. None
were classified as cloudy. Read the actual TIFF grid for aerosol sampling.
The metadata lists 20 m while the files here provide 60 m. One mirror
copy of the XML ends partway through the quality section. The audit
requires the complete preceding angle element.

The [ESA processing description](https://sentiwiki.copernicus.eu/web/s2-processing)
and [Sen2Cor manual, §2](https://step.esa.int/thirdparties/sen2cor/2.13.0/docs/OMPC.TPZ.SUM.004%20-%20i1r0%20-%20Sen2Cor%202.13.02%20Configuration%20and%20User%20Manual.pdf#page=11)
describe terrain correction and hemispherical–directional reflectance.
On July 26 the correlation of log luminance with cosine of incidence
was −0.264 overall, −0.330 within NDVI bins of width .04, and +0.094
after also controlling for management unit. A second division by the
incidence cosine would introduce a large, unsupported brightness gradient.
The runtime instead treats the measured reflectance as an approximate
diffuse material under [the regional grass BRDF](../regions/README.md).
At the mean acquisition sun elevation 47.40° with an approximately 6.3°
off-nadir view, the full-canopy Ross-Thick direct and isotropic-sky factors
have medians .900 and .914. Inverting those factors would increase the
estimated white-sky albedo by about 10%. The actual sky distribution,
canopy structure and directional correction are uncertain. This is a
remaining systematic uncertainty when relighting the terrain.

## Spectral conversion

A surface reflectance measurement from a sensor channel is a weighted
spectral integral. Interpreting B04, B03 and B02 directly as linear sRGB
can bias healthy grass. `colour.py` integrates independent field spectra
against the [ESA spectral responses](https://sentiwiki.copernicus.eu/web/s2-documents)
version 5 for S2A and S2B, and separately against the
[CIE 1931 2° observer](https://doi.org/10.25039/CIE.DS.xvudnb9b)
under [CIE D65 daylight](https://doi.org/10.25039/CIE.DS.hjfjmt59).
The CIE tables are from the International Commission on Illumination,
Vienna, 2019. Normalize the resulting linear RGB channels on a perfect
flat reflector. A ridge fit penalizes deviation from the direct visible
channels and projects corrections onto the zero-sum subspace, preserving
neutral reflectors. The prior corresponds to an assumed independent
channel noise of .001. The runtime has no matrix work.

The fit uses 1,362 canopy spectra on eight dates from
[Maksim Iakunin's Bad Lauchstädt grassland field campaign](https://doi.org/10.5281/zenodo.14777369).
The independent test uses 94 spectra from
[Ramesh Ningthoujam and Catalina Estrada Montes, Nash’s Field](https://doi.org/10.5281/zenodo.14444913).
Two of the 96 records have incomplete measurements in the test interval.
Both data sets use [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
The transformation is an estimate fitted to the German measurements. The
raw spectra and response tables are excluded from the game.

| Conversion | Leave one German date out, RMS | UK test, RMS |
|---|---:|---:|
| Direct visible S2A bands | .013027 | .013806 |
| [Sovdat et al., ASTER transform](https://github.com/sentinel-hub/natural-color/blob/master/scripts/aster_3x3_no_gamma.js#L74-L91), normalized to neutral | .005163 | .006104 |
| Three-channel S2A grass fit | .001383 | .001286 |
| Four-channel fit including NIR | .001235 | .001345 |
| Three-channel S2B grass fit | — | .001299 |

The three-channel fit transferred slightly better to the UK field. The
four-channel transform also proved more sensitive to the assumed noise.
These errors compare idealized band response against direct numerical
integration of reflectance spectra. Actual atmospheric retrieval error,
different plants, sensor calibration and mixed pixels remain additional
sources of uncertainty.

## Spatial validation

Hold out one of five sets of square blocks at a time. All July 26 visible
measurements in the test set are excluded from both the robust mean and
the local estimator. The independent guidance channels and the geometry
remain available. Evaluate only matched sites with at least 88% estimated
usable area, NIR at least .18 and sufficient training mass. The 30 m grid
was used to select the model. Wider blocks test sensitivity to missing
neighbours. The block experiments share one survey, so these are local
cross-validation results.

| Block | Sites of 5,258 | N50 mean | Unit mean | Local | NIR guided | Five predictors | Final MAE |
|---|---:|---:|---:|---:|---:|---:|---:|
| 30 m | 5,224 | .010210 | .006667 | .005393 | .005024 | .004230 | .002749 |
| 50 m | 5,185 | .010292 | .006945 | .006656 | .006038 | .005130 | .003216 |
| 80 m | 5,052 | .010176 | .007173 | .007782 | .007319 | .005915 | .003689 |

Errors are linear RGB RMS except the final mean absolute error. The
simple local and NIR comparisons have a 30 m radius. The NIR estimate
uses a Cauchy kernel with scale .035. The temporal graph cuts 621
eligible internal links, with RMS visible difference .006973, compared
with .005010 over the 8,206 retained links. This measures correspondence
with an independent spectral signal. It cannot certify legal boundaries.
A weaker mean prior of 1/64 gives slightly lower 30 m RMS (.004180) while
producing more extreme values in thinly supported areas. The 1/16 prior
keeps moderately stronger pooling in those areas.

The independent area check repeats the exclusion and then applies the
production metre-by-metre reconstruction around every held-out sample.
Integrate before dividing by managed area and retain at least 50 m² of
support per 100 m² sensor footprint. This catches mixing errors that a
point comparison at the predicted core can miss. The inputs have no
sub-pixel ground truth. These errors measure the re-integrated field
estimate at the original 10 m scale, before texture quantization.

| Block | Retained | Linear RGB RMS | MAE |
|---|---:|---:|---:|
| 30 m | 5,207 | .004280 | .002789 |
| 50 m | 5,168 | .005013 | .003173 |
| 80 m | 5,035 | .005793 | .003620 |

## Runtime representation

The nonempty area forms two widely separated clusters along the easting
axis. `shaders/plots_layout.glsl` gives the two measured rectangles in
2 m survey cells. The builder checks every sample at every level against
those data bounds, including an empty outer ring. Both C++ and GLSL
consume this layout. A future survey that exceeds the bounds will fail
the offline build until the rectangles are updated.

`assets/olden.plots.v2.zst` decompresses directly to a 16-byte version and
layout tag followed by four RGBA8 levels at 2, 4, 8 and 16 m pitch.
The first level is 1,120 × 832. RGB stores premultiplied linear
reflectance in units of .2 and A stores coverage. Keep the channels
associated when [filtering material coverage](https://jcgt.org/published/0002/02/09/paper.pdf#page=2).
A 16 m gutter at each rectangle edge keeps the entire filter footprint
valid at the coarsest level, following the [padded texture atlas
method](https://www.chrisoat.com/papers/Siggraph2008-AdvancesInRealTimeRendering-CourseNotes.pdf#page=39).
Each rectangle begins at a coordinate divisible by eight, preserving
sample alignment at all four levels. The builder rejects any field value
inside a gutter.

`loadPlots(gpu, plots, field)` runs at creation. Decoded size and tag are
checked, and Zstandard verifies the stored checksum. Compressed bytes
are freed before upload. The immutable texture occupies 4,950,400 bytes
before hardware padding, compared with 22,282,240 bytes for four dense
levels over the survey. The NVIDIA allocation was 5,560,320 bytes.
A single upload staging buffer temporarily duplicates the texels. The
compressed asset here is 457,732 bytes with Zstandard level 19. The
loader has no repacking or per-frame CPU work. Without an Olden region
it binds one black texel and skips the file entirely.

Bind `texture(plots, gpu.linear)` at land slot 27 and at slot 23 for
mirror and panorama. Include `plots.glsl` after the scene block.
`farmReflectance(region, p.xy, footprint, cosine)` takes metres from
the island southwest corner, the square root of the projected pixel area
in metres, and the cosine of incidence clamped to at least .18. After
region and rectangle culling the fetch is one hardware trilinear lookup. Beyond the 16 m representation, fade into the regional
material by 48 m. Blend with one shared `pasture` result before applying
roads, trees and lighting.

```glsl
vec4 farm = farmReflectance(region, p.xy, footprint, cosine);
g.albedo = g.albedo * (1. - farm.a) + grass.ratio * farm.rgb;
```

The previous experiment packed 118 sparse 128 m pages with a 32 × 32
directory in the first page. It used 4,080,000 bytes for the levels and
4,758,016 bytes on the device. Its dependent page lookup cost time near
the fields. A fully clamped variant of the two rectangles reduced the
low-altitude cost but sampled more often from wide views. The selected
two-rectangle layout uses one bounds rejection with absolute distances
from the chart centre. This is purely a world-coordinate decision.

## Projected pixel filter

At grazing incidence a single area cannot describe the full footprint.
[PBRT's texture filtering discussion](https://pbr-book.org/4ed/Textures_and_Materials/Image_Texture)
and [GPUOpen's anisotropic filtering study](https://gpuopen.com/learn/af-ntc-anisotropic-filtering-research/)
motivate integrating along the long axis. Here the overlay is a secondary
material on a surface that already incurs several other texture reads.
For one lookup, approximate the projected pixel by a rectangle of size
`F √c` by `F / √c` where `F` is the area-equivalent side length and `c` is
the clamped view cosine. Its average axis variance is
`F² (c + 1/c) / 24`. Matching this to a [bilinear tent](https://developer.nvidia.com/gpugems/gpugems2/part-iii-high-quality-rendering/chapter-27-advanced-high-quality-filtering)
of variance `P² / 6` gives the sampling pitch.

```text
P² = F² (c + 1/c) / 4
LOD = clamp( log2(P² / (2 m)²) / 2, 0, 3 )
```

The three-argument overload uses `P = F` as a baseline for callers
without a view angle. Both paths use the same distance fade based on
`F`. The match is approximate because the mip levels are box averages
and trilinear interpolation blends two tents. The rectangle approximation
also omits perspective variation within a pixel and the foreshortening
between the inclined surface and the horizontal survey grid.

`aperture.cpp` uses 98,304 random pixel rectangles and a second sample
after a quarter-pixel step along alternating axes. Orientations are
uniform and area-equivalent side lengths are log-uniform from 2 to 16 m.
The reference integrates 32 × 32 positions in the rectangle assuming
piecewise constant native 2 m survey texels. The error in the change
between positions is measured against the actual change of the integral.
The test excludes weather, lighting and geometry.

| Aspect ratio | RMS area, P = F | RMS area, variance match | RMS change, P = F | RMS change, variance match |
|---:|---:|---:|---:|---:|
| 1 | .026679 | .014013 | .015006 | .011825 |
| 1.5 | .027087 | .016209 | .015160 | .012881 |
| 2 | .027524 | .019930 | .014950 | .014425 |
| 3 | .027754 | .025280 | .016981 | .017482 |
| 4 | .027789 | .028371 | .018597 | .018261 |
| 5.56 | .030370 | .032656 | .023461 | .020652 |
| All | .027892 | .023688 | .017622 | .016225 |

Premultiplied green RMS fell from .0016012 to .0013583. Repeating at
16 × 16 changed aggregate coverage RMS by less than .0001 in both
models. A 10% smaller pitch gave .022394 area RMS and .017411 change
RMS. A 10% larger pitch gave .025904 and .015877. The variance match
balances the two. The most oblique cases still lose spatial accuracy.
True directional filtering could help there, at a higher sample count.

## Fidelity checks

`tests/plots.cpp` checks empty, truncated and corrupted payloads, and
all 1,237,600 texels including 165,070 required zeros. It checks the
premultiplied range, child-to-parent conservation to one packed step,
63,089 sample centres and the total integral. The estimated 653,756 m²
of managed grass before packing becomes 653,832 m² at the finest level
and 653,809 m² at the coarsest. The finest mean linear RGB is
(.04914, .05513, .01925). AddressSanitizer and UndefinedBehaviorSanitizer
runs covered the generator and CPU reader. The instrumented generator
produced a byte-identical result.

`tests/plots_gpu.cpp` compares 65,536 filtered offscreen probes and 32,768
exact centres to a double-precision CPU reference. It includes exterior
points, chart boundaries, all levels, the transition to distant terrain
and an unloaded region. [Vulkan sampling](https://docs.vulkan.org/spec/latest/chapters/textures.html)
has finite subtexel and mip interpolation precision. Filtered results
must stay within one packed code for RGB and two for coverage, while
the exact centre tolerance is 10⁻⁶. The NVIDIA validation run gave
filtered RMS .0000951, peak RGB .0003074, peak coverage .0049777, and
worst exact centre error 3 × 10⁻⁸. All unloaded probes returned zero.

The Radeon 780M validation run gave RMS .0000529, peak RGB .0001897,
peak coverage .0027937 and the same exact-centre bound. Both devices
received 13,027 probes with reference coverage above .001, plus the same
98,304 requests against the fallback. The latter include forced lookups
in the real chart rectangles to check the black fallback value as well
as the region rejection. Both runs passed synchronization validation.

## Registered comparison

The inspection used the December 26, 13:11 UTC renderer, a 1280 × 786
Olden capture and the locally retained photo. Both renderer variants
used identical shader sources with only the `FLY_PLOTS_CONTROL` switch
changing the farm return value. The control still includes the regional
grass model, roads, houses and botanical shading. These are native
display-code means. The independent terrain-ray estimate in `facets.cpp`
ignores intervening buildings and trees, so coverage describes the
underlying terrain only.

| Window origin, pixels | Size | Farm area | Estimated linear material RGB | Photo RGB | Control RGB | With farms RGB |
|---|---|---:|---|---|---|---|
| 168, 583 | 300 × 188 | 51.6% | .05149, .05538, .01934 | 63.7, 81.9, 47.2 | 76.7, 92.4, 85.2 | 82.9, 97.5, 88.8 |
| 323, 682 | 55 × 30 | 98.3% | .04820, .06119, .01855 | 63.0, 80.4, 24.4 | 62.3, 70.0, 55.7 | 85.3, 96.5, 74.0 |
| 296, 624 | 34 × 15 | 100% | .04186, .05491, .01653 | 78.3, 95.7, 32.5 | 62.3, 71.0, 59.5 | 79.0, 92.1, 74.5 |
| 371, 625 | 35 × 32 | 96.9% | .04780, .05327, .01620 | 79.0, 95.9, 27.4 | 83.0, 88.7, 75.8 | 90.6, 96.3, 78.7 |

For the full window, luma standard deviation changed from 35.50 to
30.17 against 25.93 in the photo. The 1, 2 and 4 pixel residual RMS
from [the common comparison](../matching/texture.py) went from
(8.94, 5.91, 6.44) to (8.58, 5.43, 5.67) against (6.09, 6.00, 6.45).
The two upper fields now differ in brightness from the lower field.
The lower field is darker than both in the photo, while the July survey
places its green reflectance above both. The harvest dates are unknown.
Photo agreement remains mixed and the absolute blue error is larger
with the survey. The [air-path audit](../haze/README.md) found a blue
floor above the photographed values even with a perfectly absorbing
field in the initial camera model. Camera response, illumination,
shadows, atmospheric transport and tree cover affect this comparison.
The displayed RGB observations have no role in the atlas generation.

## Cost

On the Ryzen 7 7840HS, 100 cached reads, decompressions and layout
checks after one warm-up took 1.96 / 2.92 / 3.49 ms at p50 / p95 / p99.
Creating the uploaded image under validation took 9.83 ms on the
GeForce RTX 4060 Laptop GPU and 11.07 ms on the Radeon 780M in single
trials. The Radeon allocation was 5,963,776 bytes. The fallback uses
512 bytes on NVIDIA and 256 bytes on AMD. A fully trilinear lookup
addresses up to eight 4-byte texels before cache reuse. The experiment
did not measure memory bandwidth.

The `plots-bench` program swaps paired render pipelines without changing
the descriptor sets. It uses 22 warm-up pairs then 180 adjacent AB/BA
pairs, alternating control order at each position. The 1920 × 1080
tracks use density 168 and temporal history disabled. The reference
flights advance 120 m and the separate low pass advances 45 m.
Vulkan timestamps include the work between pass markers and any device
preemption. The total excludes CPU submission and presentation.
The table reports microseconds on the RTX 4060. The paired columns use
the difference within each pair. The last column subtracts the two
independent tenth percentiles. Approximate 95% intervals resample all
180 pairs 1,000 times and do not account for time correlation.

| View | Pass | Paired p50 | Median interval | Paired p95 | Paired p99 | p10 shift |
|---|---|---:|---|---:|---:|---:|
| Olden | land | 17.41 | 13.31 to 67.58 | 1431.55 | 1861.63 | 47.10 |
| | mirror | 2.40 | 1.73 to 2.78 | 1198.66 | 1586.46 | 1.38 |
| | total | 79.90 | 13.98 to 201.95 | 1732.51 | 2138.62 | 28.45 |
| Low pass | land | 25.60 | .70 to 32.77 | 2198.53 | 3462.46 | 27.65 |
| | mirror | 3.07 | 2.75 to 4.10 | 2045.63 | 3021.86 | 4.10 |
| | total | 162.24 | −37.02 to 364.90 | 2532.86 | 3234.37 | 2.94 |
| Vatn | land | 8.19 | 5.12 to 25.60 | 1477.63 | 2263.90 | −1.02 |
| | mirror | 1.92 | 1.12 to 2.69 | 1205.34 | 1445.79 | −6.94 |
| | total | 12.38 | −251.97 to 220.48 | 1814.46 | 3539.39 | 27.20 |

The GPU was shared. Its utilization before these three runs was 38%,
36% and 41%. During an earlier pair of tests with 100% initial GPU
utilization, the Olden land median was 13.31 µs and the low land
median was −556.96 µs with an interval spanning −704.51 to +673.79 µs.
At 7% initial utilization Vatn land measured 6.14 µs. The large tails,
sign reversals and disagreements between estimators preclude a reliable
whole-frame speed claim. In particular, even a view outside the survey
can incur some cost from extra branch and shader resources. The timings
suggest an order of magnitude of tens of microseconds for typical Olden
land shading on this machine. Repeat on an idle device before using
these numbers as budgets.

## Inputs and licences

Contains modified Copernicus Sentinel data 2018. See the [Sentinel
licence](https://ewds.climate.copernicus.eu/licences/ec-sentinel) and
[Copernicus terms](https://dataspace.copernicus.eu/terms-and-conditions).
The Earth Search items above are distributed through the
[Sentinel-2 L2A COG archive](https://registry.opendata.aws/sentinel-2-l2a-cogs/).
Processing combines spectral estimates across dates and instruments,
masks them with survey geometry and reconstructs the grass material.

The atlas also adapts [N50 Kartdata](https://kartkatalog.geonorge.no/metadata/uuid/ea192681-d039-42ec-b1bc-f3ce04c189ac)
from the [Stryn SOSI archive](https://nedlasting.geonorge.no/geonorge/Basisdata/N50Kartdata/SOSI/Basisdata_4651_Stryn_25832_N50Kartdata_SOSI.zip),
[Høydedata](https://kartkatalog.geonorge.no/no/metadata/91bd03b1-54b5-4393-9fd0-3c927b4bb608)
and [Matrikkelen Bygningspunkt](https://kartkatalog.geonorge.no/metadata/uuid/24d7e9d1-87f6-45a0-b38e-3447f8d7f9a1)
©Kartverket, and [NVDB Vegnett](https://kartkatalog.geonorge.no/metadata/uuid/ad17eb84-b6b7-4fd1-99d9-b1b920421705)
©Statens vegvesen, Statens kartverk and the municipalities via Geonorge,
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
Contains data under the [Norwegian Licence for Open Government Data](https://data.norge.no/nlod/en/2.0)
distributed by [Statens vegvesen](https://dataut.vegvesen.no/dataset/vegnett-og-vegregulering-i-nvdb).
The survey uses the [lane widths](../lanes/CREDIT.md) and
[reconstructed buildings](../villages/CREDIT.md) to exclude non-field
areas. Accessed 2026-12-26. Adapted for fictional islands and unsuitable
for navigation. No endorsement is implied. See the
[game credits](../../assets/SOURCES.md) for the other survey sources.

## Reproduction

The game uses the shipped asset offline. The ordinary `make check` path
checks its contents. To regenerate it, run the following in Bash from
the repository root with the usual C++20 and Vulkan toolchain, libtiff,
libzstd, curl, Python 3, NumPy, tifffile, imagecodecs and pyproj. The
optional reference comparison also uses Pillow and SciPy.

```sh
tools/lidar
research/lanes/fetch
(cd .cache/lanes && sha256sum --check ../../research/lanes/source.sha256)
python3 research/lanes/source.py
mkdir -p .cache/plots
python3 research/plots/contours.py .cache/lanes/4651_Stryn.zip .cache/plots/fields.tsv
sha256sum --check research/plots/source.sha256
python3 research/plots/fetch.py | diff -u research/plots/ranges.txt -
```

The two required COG tiles per band are column 8, rows 4 and 5.
`ranges.txt` fingerprints the concatenation of their compressed byte
ranges, in row order. The fetcher reads the shared survey cache when
available and fills missing files under `.cache/plots`. Source versions
can change. Check the digests before comparing builds.

```sh
make -s -j2 -f Makefile -f research/plots/lab.mk BUILD=build-plots \
  build-plots/{plots-build,plots-registration,plots-assess,plots-sweep,plots-weather} \
  build-plots/{plots-aperture,plots-facets,plots-test.ok,plots-gpu,plots-bench,reference}
build-plots/plots-build .cache/plots/rebuild.zst
cmp .cache/plots/rebuild.zst assets/olden.plots.v2.zst
build-plots/plots-registration
build-plots/plots-assess
build-plots/plots-sweep | sort -g | head
build-plots/plots-aperture assets/olden.plots.v2.zst 32
build-plots/plots-test assets/olden.plots.v2.zst time
```

The reference build's SHA-256 for the compressed file is
`af7c8ade7bede0df771ac6fe0720288790cd3b0d12db9c1dd9f41a9bd5a4533a`.
Compiler floating-point settings or compression library versions may
affect the file. The calibration and acquisition checks are separate
from regeneration. They download the independent spectral tables,
scene metadata, cloud and aerosol samples.

```sh
research/plots/calibration
python3 research/plots/colour.py
build-plots/plots-weather > .cache/plots/weather.tsv
python3 research/plots/weather.py
```

For GPU validation and measurement, use a single otherwise idle GPU and
record its clocks if available. The final command needs the user's
locally retained photo. It only reports numerical statistics.

```sh
tools/validate build-plots/plots-gpu
for view in olden low vatn; do build-plots/plots-bench "$view" 180; done
build-plots/plots-facets
build-plots/reference olden .cache/plots/plot.png
build-plots/plots-bench baseline .cache/plots/base.png
python3 research/plots/facets.py .cache/plots/base.png .cache/plots/plot.png
```
