# World data

## Northern fjord

Adapted terrain data [©Kartverket](https://www.kartverket.no/), Norwegian
Mapping Authority, [DTM 10](https://kartkatalog.geonorge.no/no/metadata/fd851873-f363-46f9-9fc6-bb1b403575df),
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
[Terms of use](https://www.kartverket.no/en/api-and-data/terms-of-use).
Accessed 2026-12-26 through the [UTM 32 distribution feed](https://nedlasting.geonorge.no/geonorge/ATOM-feeds/DTM10UTM32_AtomFeedDEM.xml).

- [6803-1](https://nedlasting.geonorge.no/geonorge/Basisdata/DTM10UTM32/DEM/Basisdata_6803-1_Celle_25832_DTM10UTM32_DEM.zip)
- [6804-4](https://nedlasting.geonorge.no/geonorge/Basisdata/DTM10UTM32/DEM/Basisdata_6804-4_Celle_25832_DTM10UTM32_DEM.zip)

The game adapts relief around Geirangerfjord into a fictional island.
The surveys were realigned, resampled, blended, cropped, shifted in elevation,
given new coastlines and quantized. No accuracy or endorsement is implied.
The scenery is unsuitable for navigation. The source checksums and reconstruction
steps are in `tools/dtm`. Keep the credit with screenshots and other derivatives.

`cascades.zst` stores drainage derived from the modified `fjord.efh` and
`olden.efh` height fields, adapted from [© Kartverket](https://www.kartverket.no/)
under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The flow
model in `research/uplands/cascades.cpp` is procedural. It does not record
surveyed waterfalls or measured discharge.

## Cliff surface

[Rock Face 03](https://polyhaven.com/a/rock_face_03) from Poly Haven,
[CC0](https://polyhaven.com/license). The game uses a packed material
derived from the diffuse, normal, ambient occlusion and displacement data.
`tools/rock` contains source file hashes and generates the mip chain.

## Oldedalen

The Oldedalen island uses the same [©Kartverket](https://www.kartverket.no/)
DTM 10 survey and [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)
license, combining 6803-1 above with [6803-2](https://nedlasting.geonorge.no/geonorge/Basisdata/DTM10UTM32/DEM/Basisdata_6803-2_Celle_25832_DTM10UTM32_DEM.zip).
The centre of the island corresponds to E 379200 N 6845000 in UTM zone 32.
A 34.05 m vertical shift brings the surface of Oldevatnet to the water plane.
The outer coast and sea level are fictional. See `tools/dtm` for reconstruction.


## Oldedalen canopy survey

Surface and terrain elevation grids from [Høydedata](https://kartkatalog.geonorge.no/no/metadata/91bd03b1-54b5-4393-9fd0-3c927b4bb608)
[©Kartverket](https://www.kartverket.no/), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/),
accessed 2026-12-26 through the public
[DOM](https://hoydedata.no/arcgis/rest/services/DOM/ImageServer)
and [DTM](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer)
services. Difference of surface and ground levels, sampled to a 1 m grid,
filtered and quantized for the woodland. Objects above ground include
structures and survey errors. The model is a visual approximation.

## Corrected ground, agricultural plots and fractional cover

Both Norwegian tiles include newer [DTM observations](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer)
from the Norwegian Mapping Authority [© Kartverket](https://www.kartverket.no/)
under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The newer
terrain was reprojected, aligned, fused with the older DTM and resampled.
See [survey processing](../research/geology/README.md).
The `fjord.bands.zst` and `olden.bands.zst` terrain refinements adapt
the same [© Kartverket DTM](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer)
under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The
game samples 2.5 m ground controls, clips corrections against the coarser
grid and quantizes their shared edges and interiors into a dictionary.
The island shaping and all material interpretations are fictional. See
[methods and validation](../research/geology/bands.md).

Contains modified Copernicus Sentinel data 2018. [Conditions](https://dataspace.copernicus.eu/terms-and-conditions)
and [licence](https://ewds.climate.copernicus.eu/licences/ec-sentinel).
Surface reflectance sampled from Sentinel-2 L2A, 6 June 2018 (S2A), 8 June 2018 (S2B), 1 July 2018 (S2B) and
26 July 2018 (S2A), 32VLP and 32VMP, via [Earth Search](https://earth-search.aws.element84.com/v1/)
and [AWS Sentinel COGs](https://registry.opendata.aws/sentinel-2-l2a-cogs/).
The terrain model uses vegetation and snow indices, a fit to canopy
height observations and relative reflectance. The plot survey adds local
visible reflectance within mapped cultivated polygons from the same N50
source as the trail data below. The dates and harvest conditions differ
from the photos. See `tools/sentinel`, `research/geology/early`, 
`tools/vegetation.cpp` and [pasture mapping](../research/plots/README.md).
On the fictional outer coast of each island, `fjord.veg` and `olden.veg`
use [terrain-conditioned estimates](../research/geology/coastfit.md)
of vegetation, canopy, snow and brightness learned from the same surveys.
The resulting changed areas are synthetic.
`olden.plots.meadow.zst` adapts [Stryn N50 Kartdata](https://kartkatalog.geonorge.no/metadata/uuid/ea192681-d039-42ec-b1bc-f3ce04c189ac)
and [terrain heights](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer)
© Kartverket, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
Contains modified Copernicus Sentinel data 2018 and 2022.
The 2022 margins of `olden.veg` and `olden.plots.meadow.zst`
combine [August 31 surface reflectance](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2A_32VLP_20220831_0_L2A) with
[terrain](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer) and
[surface heights](https://hoydedata.no/arcgis/rest/services/DOM/ImageServer)
from © Kartverket under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
See the [alignment and repeat observations](../research/lowland/recovery.md).
The game infers
[field boundaries and cut directions](../research/lowland/README.md)
and [gravel surfaces and work tracks](../research/lowland/quarries.md)
from these surveys. The track positions are fictional.

## Other regions and ground materials

Contains modified Copernicus Sentinel data 2026 for Skye.
Skye terrain adapts NASA JPL [NASADEM HGT V001](https://doi.org/10.5067/MEaSUREs/NASADEM/NASADEM_HGT.001).
[Grass Ground](https://polyhaven.com/a/grass_ground) by Charlotte Baglioni,
Poly Haven [CC0](https://polyhaven.com/license), provides the shortest-scale
surface colour and normal variation. The metre-scale relief adapts a patch
of Scottish terrain from the Scottish Government and JNCC.
Contains public sector information licensed under the [Open Government Licence v3.0](https://www.nationalarchives.gov.uk/doc/open-government-licence/version/3/).
See [regional credits, dates and alterations](../research/regions/README.md).

## Aircraft finish

[Metal 027](https://ambientcg.com/view?id=Metal027) and
[Painted Metal 002](https://ambientcg.com/view?id=PaintedMetal002)
by ambientCG under [CC0](https://docs.ambientcg.com/license/). These are
procedural materials. We estimate surface gradients, finish variation and
linear reflectance ratios offline. Colour and markings are modelled separately.
`tools/enamel` contains archive hashes and the exact reconstruction steps.
No historic airframe surface measurements are implied.

## Norwegian lanes and trails

The road and trail network in `assets/lanes.efl` adapts [N50 Kartdata](https://kartkatalog.geonorge.no/metadata/uuid/ea192681-d039-42ec-b1bc-f3ce04c189ac)
[©Kartverket](https://www.kartverket.no/) and [NVDB Vegnett](https://kartkatalog.geonorge.no/metadata/uuid/ad17eb84-b6b7-4fd1-99d9-b1b920421705)
©Statens vegvesen, Statens kartverk and the municipalities, via Geonorge,
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

Contains data under the [Norwegian Licence for Open Government Data (NLOD)](https://data.norge.no/nlod/en/2.0)
distributed by [Statens vegvesen](https://dataut.vegvesen.no/dataset/vegnett-og-vegregulering-i-nvdb).
The game matches calculated pavement widths from NVDB object type 838 to
road segments. NVDB Les object types 99 and 241 inform the markings and
pavement survey under the same NLOD licence. The game supplies estimates
where width data are missing.

Accessed 2026-12-26. ExploraFly3 reprojects, simplifies, clips and quantizes
the lines, omits tunnels and bridges, and interprets surface materials,
widths and markings for fictional islands. Coverage is partial. These
adaptations are unsuitable for navigation. No endorsement is implied.

Access links into the farm plots are inferred for the game. Gate approaches
use land classes from [AR50 © NIBIO](https://wfs.nibio.no/cgi-bin/ar50_2?SERVICE=WFS&VERSION=2.0.0&REQUEST=GetCapabilities)
under the [Norwegian Licence for Open Government Data v1.0](https://data.norge.no/nlod/en/1.0).
The roadside geometry study also adapts object types 5 and 14 from
[Statens vegvesen NVDB Les](https://nvdbapiles.atlas.vegvesen.no/swagger-ui/index.html)
under [NLOD 2.0](https://data.norge.no/nlod/en/2.0). Positions and shapes are
simplified. Accessed 2026-12-26.

### Oldedalen crossings

Three bridge profiles in `engine/lanes_spans.inc` adapt [NVDB Bru](https://dataut.vegvesen.no/dataset/bruer)
object type 60 from Statens vegvesen under [NLOD 2.0](https://data.norge.no/nlod/en/2.0)
and the [©Kartverket](https://www.kartverket.no/) DOM and DTM above under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The fitted deck
curves follow the survey. Supports, approaches, parapets, materials and
railings are visual approximations. Accessed 2026-12-26.

The short concrete and steel spans in `engine/lanes_slabs.inc` additionally use
[©Kartverket DOM](https://hoydedata.no/arcgis/rest/services/DOM/ImageServer)
and [DTM](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer) at 0.5 m
under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), accessed
2027-01-01. Deck dimensions use the same NVDB Bru edition. Approach
alignment, widths and edge markings use the above Vegnett and NVDB Les
sources. The game fits linear grades and joins them to simplified terrain.

## Tafjordfjella

The terrain and cover in `tafjord.efh` and `tafjord.veg` adapt data from
[©Kartverket](https://www.kartverket.no/), Norwegian Mapping Authority,
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
[Terms of use](https://www.kartverket.no/en/api-and-data/terms-of-use).
Accessed 2026-12-26. Sources include [DTM 10](https://kartkatalog.geonorge.no/no/metadata/fd851873-f363-46f9-9fc6-bb1b403575df)
tiles [6804-4](https://nedlasting.geonorge.no/geonorge/Basisdata/DTM10UTM32/DEM/Basisdata_6804-4_Celle_25832_DTM10UTM32_DEM.zip)
and [6904-3](https://nedlasting.geonorge.no/geonorge/Basisdata/DTM10UTM32/DEM/Basisdata_6904-3_Celle_25832_DTM10UTM32_DEM.zip),
the newer [DTM](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer)
and the Oldedalen [surface](https://hoydedata.no/arcgis/rest/services/DOM/ImageServer)
and ground samples used to estimate canopy cover. The 10 m terrain grid
centres on E 420440 N 6895000 in ETRS89 / UTM zone 32N. The surveys were
aligned, resampled, blended, cropped, lowered by 2.5 m, given a fictional
coastline and quantized. The scenery is unsuitable for navigation.

Contains modified Copernicus Sentinel data 2018.
[Sentinel data licence](https://ewds.climate.copernicus.eu/licences/ec-sentinel).
The cover map uses Sentinel-2 L2A granules 32VMP and 32VMQ from 8 June 2018
(S2B) and 26 July 2018 (S2A) through the
[AWS Sentinel COG archive](https://registry.opendata.aws/sentinel-2-l2a-cogs/).
The two mosaics supply vegetation and snow indices, estimated canopy cover
and relative reflectance. No endorsement is implied.

From the project root, prepare the Norwegian source caches with `tools/dtm`,
`tools/lidar`, `tools/sentinel` and `research/geology/early`, then run
`python3 research/bankview/fetch.py` and `research/bankview/rebuild`.
The last command rebuilds both assets in `.cache/bankview/assets/`.
Source checks are in `research/bankview/fetch.py`, `spectra.sha256` and
`rebuild`. Retain the credits when redistributing derivatives.

## Oldedalen settlements

`assets/olden.efb` adapts [Matrikkelen Bygningspunkt](https://kartkatalog.geonorge.no/metadata/uuid/24d7e9d1-87f6-45a0-b38e-3447f8d7f9a1),
[Høydedata](https://kartkatalog.geonorge.no/no/metadata/91bd03b1-54b5-4393-9fd0-3c927b4bb608)
and [N50 Kartdata](https://kartkatalog.geonorge.no/metadata/uuid/ea192681-d039-42ec-b1bc-f3ce04c189ac)
[©Kartverket](https://www.kartverket.no/), plus
[NVDB Vegnett](https://kartkatalog.geonorge.no/metadata/uuid/ad17eb84-b6b7-4fd1-99d9-b1b920421705)
©Statens vegvesen, Statens kartverk and the municipalities, via Geonorge,
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

Accessed 2026-12-26. ExploraFly3 fits simplified roof volumes to sampled
surface and terrain grids near registered building points, constrains their
placement against roads, checks them against trails and quantizes them in local island
coordinates. Facades, materials and details are fictional. Coverage is partial.
The adaptation is unsuitable for navigation. No endorsement is implied.
See also the [road and bridge sources](#norwegian-lanes-and-trails).

## Stryn and Stranda holdings

`assets/holdings.efz` adapts [Matrikkelen Bygningspunkt](https://kartkatalog.geonorge.no/metadata/uuid/24d7e9d1-87f6-45a0-b38e-3447f8d7f9a1),
[Høydedata](https://kartkatalog.geonorge.no/no/metadata/91bd03b1-54b5-4393-9fd0-3c927b4bb608)
and [N50 Kartdata](https://kartkatalog.geonorge.no/metadata/uuid/ea192681-d039-42ec-b1bc-f3ce04c189ac)
[© Kartverket](https://www.kartverket.no/) via Geonorge,
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), accessed 2027-01-01.
ExploraFly3 derives land-use runs, building locations, visual families and
simplified dominant roof volumes. Coverage is partial. Architecture and
landscaping are fictional. Unsuitable for navigation. No endorsement is
implied. See [measurements and provenance](../research/villages/holdings/README.md).

## Desert and canyon data

Contains modified Copernicus Sentinel data 2026. Namib relief adapts NASA JPL
NASADEM HGT V001 and uses small-scale U.S. Geological Survey 3DEP residuals.
The Canyonlands survey uses USGS 3DEP elevation and Sentinel-2A tile 12SWH.
The game resamples these datasets, changes the datum and shapes coastlines
and waterways for flight. See the [regional source notes](../research/regions/README.md).

## Oldedalen crown envelopes

`assets/olden.efc` and the fitted `assets/stands.efp` distribution adapt [Høydedata](https://kartkatalog.geonorge.no/no/metadata/91bd03b1-54b5-4393-9fd0-3c927b4bb608)
and [Matrikkelen building points](https://wfs.geonorge.no/skwms1/wfs.matrikkelen-bygningspunkt?service=WFS&request=GetCapabilities)
from [© Kartverket](https://www.kartverket.no/), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/),
accessed 2026-12-26. Contains modified Copernicus Sentinel data (2018).
The reconstruction infers peaks and crown extents from 1 m terrain and
surface grids and the vegetation index, then excludes mapped building
and road conflicts. Road and path sources, modifications and licences
are listed under [Norwegian lanes and trails](#norwegian-lanes-and-trails).
The [canopy study](../research/crowns/README.md) describes the processing
and uncertainty. This is a visual approximation of the observed canopy.

## Norwegian tree composition

Kilde: NIBIO. `assets/species.zst` contains modified
[SR16 raster data](https://kartkatalog.geonorge.no/no/metadata/5de45872-f534-4e97-840e-3cfd8db04398)
from the Norwegian Institute of Bioeconomy Research under the
[Norwegian Licence for Open Government Data v1.0](https://data.norge.no/nlod/en/1.0).
Accessed 2027-01-01. The [generator](../research/branches/atlas/species.py)
crops and joins the 16 m dominant tree classes in the
[Vestland](https://kart8.nibio.no/uttak_Download/sr16raster/46_25832_sr16_RASTER.zip)
and [Møre og Romsdal](https://kart8.nibio.no/uttak_Download/sr16raster/15_25832_sr16_RASTER.zip)
county grids. The game infers individual spruce, pine and broadleaf trees
on the two fictional islands. No accuracy or endorsement is implied.

## Graded roads

The road grades in `olden.grade.zst` and `fjord.grade.zst` combine the
[Norwegian lanes and trails](#norwegian-lanes-and-trails) inputs, including
the elevation of the centreline where available, with terrain grids from
[© Kartverket](https://www.kartverket.no/), including the Oldedalen 1 m
ground survey. The vertical fit, shoulder blending and terrain changes are
approximations for flight. Source notices above apply to these derivatives.

The 2.5 m residual surveys in `olden.crag.zst` and `fjord.crag.zst` are
adapted from the [Høydedata DTM service](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer)
by [© Kartverket](https://www.kartverket.no/) under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The 26 December
2026 and 1 January 2027 windows were aligned in EPSG 25832, adjusted for
the island boundary, resampled, masked against roads and water, decomposed
into bands, constrained to the game's control heights and quantized.
The [extraction procedure](../research/geology/README.md) lists the sites.
The reconstructed relief is for fictional flight only.

The synthetic stand in `heath.mat.zst` is generated by
[heath.py](../research/geology/heath.py). Its scale was checked against
paired [DTM](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer)
and [DOM](https://hoydedata.no/arcgis/rest/services/DOM/ImageServer)
windows from [© Kartverket](https://www.kartverket.no/) under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
[The comparison](../research/geology/heath_sites.py) measures surface
separations and their spatial variation. Individual clumps are fictional.

## Iceland

Adapted from [ÍslandsDEM v1.0, 10 m](https://ftp.natt.is/gisdata/raster/IslandsDEMv1.0_10x10m_isn93_zmasl.tif)
by [© Náttúrufræðistofnun](https://www.natt.is/en/node/3867) (Landmælingar Íslands),
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Resampled, quantized
and altered at the island coast for this game. Contains modified Copernicus
Sentinel data 2026. Cover uses [Sentinel-2B L2A, 25 August 2026](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2B_27WXM_20260825_0_L2A)
under the [Sentinel licence](https://ewds.climate.copernicus.eu/licences/ec-sentinel).
The adaptation is fictional and unsuitable for navigation.

## Kerrville terrain and airfield imagery

`assets/kerrville.ground.zst` combines public-domain elevation and orthoimagery
aligned to Runway 12 at Kerrville Municipal Airport (KERV):

- Elevation grids (2 m near, 10 m valley, 40 m far) from the
  [USGS 3DEP Elevation ImageServer](https://elevation.nationalmap.gov/arcgis/rest/services/3DEPElevation/ImageServer)
  (public domain / US Government work). On both paved runways the grid uses the
  [measured longitudinal grade and crossfall](../research/traveler/grade.md)
  from the USGS returns. The endpoints and widths follow the
  [KERV airport data](https://www.airnav.com/airport/KERV).
- Ground and cover use the same public USGS point clouds and four-band
  USDA NAIP survey as the trees and roofs below. The four terrain channels
  store estimates of ground reflectance, vegetation and water support,
  compacted surfaces and sky visibility.
- The [US Census Bureau 2025 TIGER/Line road file for Kerr County](https://www2.census.gov/geo/tiger/TIGER2025/ROADS/tl_2025_48265_roads.zip)
  supplies public route candidates. `kerrville.roads.zst` combines these
  with [survey estimates](../research/traveler/roads.md) of alignment,
  width and elevated decks. The grade also contributes to the terrain.

Processed by `research/traveler/pack_ground.py`. Unsuitable for navigation.

`kerrville.valley.zst` extends the survey with public US Government data
retrieved on 1 January 2027 from the [USGS 3DEP Elevation ImageServer](https://elevation.nationalmap.gov/arcgis/rest/services/3DEPElevation/ImageServer)
and the [USDA NAIP four-band mosaic served by USGS](https://imagery.nationalmap.gov/arcgis/rest/services/USGSNAIPImagery/ImageServer).
The [valley processor](../research/traveler/valley.py) projects the elevations
onto the runway grid, recovers the earlier survey footprint and classifies
woody cover, hard surfaces, open water and live grass in UTM zone 14N.
Dry ground fills the remaining area. Classification is approximate.
The game stores fractional areas and generates its own surface lighting.

The [Kerrville study](../research/traveler/README.md) describes the
measurements used to reconstruct `kerrville.track` from the approach in
[Kick Ass Adventure’s Grumman Traveler flight](https://youtu.be/SvJ_o_QdmI0?t=118).
The track contains motion parameters only. The separate `kerrville.shell.zst`
contains the positions, normals, seam coordinates and triangle indices
of the reconstructed cabin header. See [the fitting notes](../research/traveler/rig.md).
The runtime generates the lighting fixtures and architectural details.
Model dimensions and fitting choices are approximate and unsuitable
for navigation.

`kerrville.stand.zst` and `kerrville.props.zst` are derived from [USGS 3DEP lidar point clouds](https://data.usgs.gov/datacatalog/data/USGS%3Ab7e353d2-325f-4fc6-8d95-01254705638a),
public US Government survey TX_Hurricane_B1_2018, NAD83(2011) UTM zone 14N.
Roof sections and possible door orientations also use a four-band
[USDA NAIP aerial survey dated 20 August 2024](https://planetarycomputer.microsoft.com/api/stac/v1/collections/naip/items/tx_m_2909908_nw_14_060_20240820),
Texas quarter quad `tx_m_2909908_nw_14_060_20240820`, 60 cm, NAD83 UTM zone 14N.
See [canopy reconstruction](../research/traveler/canopy.md) for tile
identifiers and processing. The engine generates trunks, foliage and
lighting. Tree species, branches and stem counts are inferred.

The stand and sky exposure in `kerrville.ground.zst` also adapt
[NAIP-CHM v1](https://data.ntsg.umt.edu/naip-chm-v1/README.txt),
Working Lands Science Team, University of Montana, copyright © 2026
University of Montana, [doi:10.1038/s41597-026-07549-w](https://doi.org/10.1038/s41597-026-07549-w),
under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
[Regrowth estimation](../research/traveler/regrowth.md) describes the
registration, height rescaling, change detection, crown fitting and
recalculation of sky obstruction using the 2018, 2022 and 2024 models
and the 2024 aerial survey above.

`kerrville.paint.zst` contains [vector marking estimates](../research/traveler/markings.md)
from the intensity of the same public USGS laser returns. The numeral
shapes use [FAA AC 150/5340-1M, figure A-6](https://www.faa.gov/documentLibrary/media/Advisory_Circular/150-5340-1M-Chg-1-Airport-Markings.pdf#page=124).
For the near ends of the eight Runway 12 threshold stripes use the
repainting gap in [§2.5.3](https://www.faa.gov/documentLibrary/media/Advisory_Circular/150-5340-1M-Chg-1-Airport-Markings.pdf#page=45).
The [TxDOT maintenance scope](https://www.dot.state.tx.us/avn/avninfo/addendum/construct/ntb4222avsami00000rbad1.pdf#page=27)
and the above flight support updating this dimension since the survey.
Displaced-threshold arrows follow [figure A-7](https://www.faa.gov/documentLibrary/media/Advisory_Circular/150-5340-1M-Chg-1-Airport-Markings.pdf#page=125)
with the surveyed shaft starts, bar position and strip axis.
The Runway 12 taxiway lead-on uses [§4.2](https://www.faa.gov/documentLibrary/media/Advisory_Circular/150-5340-1M-Chg-1-Airport-Markings.pdf#page=72)
and a circular fit to the [USDA NAIP orthoimage served by USGS](https://imagery.nationalmap.gov/arcgis/rest/services/USGSNAIPImagery/ImageServer),
tile `m_2909908_nw_14_060_20220606`. The shape and paint colours are
estimates. No imagery is stored in the paint pack.

## Stock pilot

The neutral scalp, ears and face in `aviator.efp` derive from
[Human Base Meshes 1.4.1](https://www.blender.org/download/demo-files/#assets)
by Blender Studio and contributors. The
[original mesh bundle](https://mirror.blender.org/demo/asset-bundles/human-base-meshes/human-base-meshes-bundle-v1.4.1.zip)
is [CC0](https://creativecommons.org/publicdomain/zero/1.0/).
The cooker selects the realistic animation head, sets the distance between
globe centres to 64 mm, trims the occiput and adds the cervical surface,
eyes, brows, beard and curls. The package carries the generic mesh only.
`aircraftlight.efa` contains light transport coefficients for the stock aircraft
and pilot. No portrait photographs or player-specific data enter either asset.
