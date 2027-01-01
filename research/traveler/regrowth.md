# New canopy along the Runway 12 approach

The original [crown survey](canopy.md) measures 2018. Successive public
height models show young trees filling some of the cleared strip outside
the airport fence. We can retain the laser geometry and add only crowns
that have evidence of sustained growth. The simulator receives small
geometric records and the loss of diffuse sky exposure beneath them.
Neither source photography nor pilot imagery ships in these records.

## Sources and uncertainty

[NAIP-CHM v1](https://data.ntsg.umt.edu/naip-chm-v1/README.txt), Working
Lands Science Team, University of Montana, copyright © 2026 University of
Montana, [doi:10.1038/s41597-026-07549-w](https://doi.org/10.1038/s41597-026-07549-w),
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The
[license](https://data.ntsg.umt.edu/naip-chm-v1/LICENSE.txt) permits
adaptation. This use registers and rescales three 60 cm height estimates,
detects growth and fits an approximate geometry. We separately test the
red, green and near-infrared response of the public
[20 August 2024 USDA NAIP survey](https://planetarycomputer.microsoft.com/api/stac/v1/collections/naip/items/tx_m_2909908_nw_14_060_20240820).
These observations share imagery. The two sources are correlated.

The sample lattice covers −220 to 220 m across and −414 to −122 m
along the strip in runway coordinates. It stops outside the fence.
Register to the laser crown envelope on the flanks, excluding the gap
from −42 to 23 m across. Maximise correlation of the smoothed envelopes,
capped at 8 m. A one-texel correction towards the approach end aligns
2018 and 2022. The latest model needs no shift. Match the median ratio
of envelope heights inside continuous 3–9 m cover. Withhold cells
where the sum of the two 50 m block indices is divisible by four.

| Model year | Scale on fit blocks | Scale on held blocks |
| --- | ---: | ---: |
| 2018 | 0.99 | 0.96 |
| 2022 | 1.11 | 1.15 |
| 2024 | 1.24 | 1.27 |

Use unit scale in 2018. The ratios convert to the existing upper
envelope convention. Individual lidar returns can penetrate that surface.
They also predate the regrowth. On 1,357 held cells with young cover and
sampled 2018 laser returns, the adjusted 2024 heights have a +0.73 m
median bias and 1.37 m absolute error relative to those returns.

Require a vegetated spectrum, a measurable 2022 crown and at least 1 m
of growth over both 2018 estimates. Limit the 2024 envelope to 1.2 m
above the neighbouring 2022 upper estimate. Use the existing cap fitter
and reject small fragments and any crown that could reach a road or
building. Retain all 134,355 original caps and add 121 with median
height 4.84 m and radius 2.04 m. At their centres, 84 already exceed
2 m in the unused [October 2020 model](https://data.ntsg.umt.edu/naip-chm-v1/2020/14/m_2909908_nw_14_060_20201002_chm.tif).
Only 26 exceed that height in the 2018 model. Median centre heights
in 2018, 2020, 2022 and 2024 are 1.07, 2.35, 3.21 and 4.07 m before
rescaling. Dates, crown sizes, subsequent clearing and individual stems
remain uncertain.

Update the sky fraction by differencing the same 16-direction terrain
horizon integral before and after the additions. This preserves the
original terrain, road survey, surface properties and older shadows.
4,444 of 4,194,304 sky samples lose exposure. The nearest new crown
has 1.23 m clearance to the road edge even at 1.5 times its radius.

## Reproduction

Use the [canopy tools](canopy.md) plus imagecodecs. Supply the original
four-band NAIP GeoTIFF as `$naip` and use the lidar-based stand and
ground prior to this step. From the repository root, with zstd available,
the following rebuilds both outputs.

```bash
mkdir -p .cache/young/base
for layer in ground props roads stand; do
    git show 99bca96:assets/kerrville.$layer.zst > .cache/young/base/kerrville.$layer.zst
done
for day in 20180530 20220606 20240820; do
    curl -fL "https://data.ntsg.umt.edu/naip-chm-v1/${day:0:4}/14/m_2909908_nw_14_060_${day}_chm.tif" \
        -o .cache/young/${day}.tif
done
python research/traveler/regrowth.py .cache/young/base .cache/young/rebuilt \
    "$naip" .cache/young/{20180530,20220606,20240820}.tif
```

Two builds produced byte-identical assets. Frozen native 1920 × 1080
views, each warmed for six frames, isolate the geometry and ambient
exposure changes against `99bca96`. In the strip from −48 to 25 m across
and −400 to −131 m along, select land samples using the unmodified
ground projection. In 15 one-second samples the mean absolute RGB error
falls from 12.25 to 11.33 levels. In 18 different poses it falls from
12.34 to 11.91. Within 4 × 4 pixel blocks the held RMS luma variation
moves from 1.58 to 1.94 against observed 2.01. The strip is small and the
whole-land held average rounds to 8.74 before and after. The early
central stand is still too bright and sparse in places.
