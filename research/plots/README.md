# Reconstructing the Olden meadows

The agricultural layer represents the part of the Oldedalen island where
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

