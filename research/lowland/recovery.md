# Vegetation on recently moved ground

A height survey can describe a newly excavated wall while an older surface
map still describes the forest that grew there. In the first Sandnes test
the tree generator and the ground material also disagreed about which
piles were vegetated. A distance fade could hide this from one direction.
Here both systems use the same local observations.

## Inputs and uncertainty

The four [N50 windows](quarries.md) cover five potential extraction sites.
The mask follows polygon interiors including holes. The survey can contain
trees, bare aggregate, returning grass and a mix of all three. No aerial
photograph or screen-space mask is stored in the game.

* [Surface](https://hoydedata.no/arcgis/rest/services/DOM/ImageServer)
  and [ground](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer)
  observations adapted from © Kartverket under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
  Both height services list NDH Stryn 10pkt 2022 (5890) at all four
  centres. The mosaic service can change. Fetch the same 0.5 m grid for
  both, check CRS, centres and SHA-256, then take the difference.
* Contains modified Copernicus Sentinel data 2022.
  Use [S2A 32VLP 31 August](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2A_32VLP_20220831_0_L2A)
  and the [L2A COG archive](https://registry.opendata.aws/sentinel-2-l2a-cogs/).
  [Terms](https://dataspace.copernicus.eu/terms-and-conditions) and
  [licence](https://ewds.climate.copernicus.eu/licences/ec-sentinel).
  B04, B03, B02 and B08 are in one 10 m UTM zone. The archive has
  applied the processing baseline offset. Convert values by 0.0001.
* [Fractional cover](https://www.ga.gov.au/scientific-topics/dea/dea-data-and-products/dea-fractional-cover)
  can include dry residue as well as vegetation and bare soil.
  [Mountain unmixing](https://www.sciencedirect.com/science/article/pii/S1569843226005686)
  highlights the problem of mixed vegetation. Four bands and one date
  here constrain a green fraction, with tall cover estimated separately.
  Fines, residual organic matter and dormant cover remain uncertain.

## Estimate

[exposure.py](exposure.py) first discounts vertical scatter explained by
terrain slope and ground roughness. The remaining height excess is a
spatial prior. A mown surface may be green even where that prior is zero.
Register each optical window to the structural prior by normalized
correlation, with one translation and a weak penalty for large shifts.
Offsets (east, north in metres) were west (0, −2), shore (+1, −1),
north (0, −3), Sandnes (+3, −1). Use the same registration for both
reflectance and the canopy table.

For each window, solve for a bounded metre-grid cover field. The forward
measurement is a separable blur and 10 m sampling at the registered centres.
The 5.1 m Gaussian standard deviation models sensor and resampling blur
together. It implies a transfer of about 0.277 at native Nyquist.
See the [Sentinel performance report, section on spatial quality](https://sentiwiki.copernicus.eu/__attachments/1673423/OMPC.CS.APR.005%20-%20S2%20MSI%20Annual%20Performance%20Report%202024%20-%201.1.pdf#page=29).
The objective combines optical residuals, distance to the prior, and
neighbour differences. Reduce coupling across changes in vegetation height
or grade so a patch can stop at an excavated lip. The transpose of the
same sparse operator propagates residuals. Use 32 accelerated projected
gradient steps. The row mass, maximum column mass and graph degree bound
the step size. The metre field is an estimate. It is not a metre survey
of plant species.

[refresh.py](refresh.py) publishes the integrated green signal, canopy
support above the 2–5 m transition and slope-adjusted brightness to
the vegetation cells. Keep the snow nibble. A two-cell margin supplies
filter support. Starting from the [base vegetation](../../tools/vegetation.cpp)
changed 2,585 of 16,777,216 cells. Summed canopy area in those windows
and margins grew from 47,753 to 54,020 m², although the phantom stand
on the Sandnes face disappears. Repeating the operation changes zero cells.
The updated table applies to terrain, placement and the forest generator.

The EFM2 [atlas](quarries.py) stores mineral and disturbed area separately.
Premultiply reflectance by the latter. Store two coordinates retaining
linear luminance and red–blue contrast. Predict green as the mean of
red and blue plus 0.008, projecting 0.715 of the residual onto all channels
before packing. The RMS middle-band residual before projection is 0.00220.
At runtime the recovered area goes through the vegetation shader. Active
mineral coverage is integrated directly from metres to 2.5 m then to
10 m. Half of each fifth metre belongs to each side. The fine raster
occupies the unused alpha plane of the directory, with shared borders.
Reuse sampled stone elevation to sort interleaving grains near a transition.
Smooth back to the integrated fraction under increasing filter support.

## Checks

Run the [ordinary build](README.md) and then
`python3 research/lowland/repeat.py --fetch`. Subsequent runs can omit
`--fetch`. Evaluate 1,786 cells with at least half the area mapped.
Independently register each withheld date using the same laser prior.
Project the predicted coverage through that date's footprint. The packed
test includes rounding and backing the 2.5 m field onto metres before
clipping to N50. Page integrity after clipping is checked separately.
Errors are fractions of area.

| Withheld date | Reconstruction | MAE | RMSE | p90 absolute |
| --- | --- | ---: | ---: | ---: |
| 29 Aug | Bilinear | .0840 | .1318 | .2353 |
| 29 Aug | Guided 1 m | .0862 | .1288 | .2294 |
| 29 Aug | Packed 2.5 m | .0860 | .1283 | .2284 |
| 3 Sep | Bilinear | .0402 | .0630 | .1115 |
| 3 Sep | Guided 1 m | .0386 | .0532 | .0878 |
| 3 Sep | Packed 2.5 m | .0390 | .0535 | .0872 |

August 29 is a weaker match, especially in the west. Mean absolute error
rises slightly on that date while the tails improve. The comparison tests
repeatability at optical scale. Subpixel layout, water content, material
type and individual plant locations still need separate ground checks.
