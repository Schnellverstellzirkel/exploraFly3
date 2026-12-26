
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
