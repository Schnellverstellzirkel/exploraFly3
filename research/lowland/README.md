# Cultivated ground outside the Olden lidar window

The white patches in the route 7 valley were mostly **exposed rock**.
Only 98 of 199,874 mapped 10 m centres had any encoded snow. The shader
used green biomass to decide how much bedrock to expose. Now a second
estimate keeps soil under short grass on gentle Norwegian valley floors,
even in gaps in mapped land. It fades with brightness, slope, altitude and
proximity to the waterline. Snow still comes from the deposit solver.
Flat, partly vegetated rock remains a possible source of error.

## Field observations and decisions

* In [Visit Nordfjord's Yri Outdoor aerial photo](https://booking.nordfjord.no/en/to-do/1974380/yri-outdoor/showdetails)
  the [2835 × 1888 image](https://images.citybreakcdn.com/image.aspx?ImageId=9297026)
  at (1398, 360), 1090 × 390, shows adjacent gold and lime-green fields,
  narrow parallel lines and rounded ends inside a dark margin. An early
  two-directional pattern read as a grid. The final model uses one heading
  per worked area. It leaves space for turning at the edge.
* At distance in [Oldedalen](https://s7e5a.scene7.com/is/image/aida/ausflug_may16_mitdemtrollmobildenbriksdalgletscherentdecken?dpr=off&qlt=85&ts=1752599483140)
  ([AIDA](https://aida.de/hafen/maloy), 1920 × 1078 at (320, 540),
  1152 × 298), green parcels and irregular tree belts dominate. Cut lines
  are subtle. The game has less vivid greens and thinner tree belts here.
* In [USAF low-level Mach Loop footage](https://www.dvidshub.net/video/840385/low-level-flying-through-mach-loop)
  (Tech. Sgt. Rachel Maxwell, 14 April 2022), the lower left window
  (0, 844), 500 × 235, sampled every 0.4 s from 23.3 s, shows broad fields
  sliding past behind nearer hedges. We checked the game chase pass for
  stable ground motion and disappearing fine detail. This is a motion cue
  from another landscape and season. No reference images supply game pixels.

[Fields of Planet](https://arxiv.org/abs/2607.04449) reports large boundary
uncertainty at 10 m. [Sub-parcel observations](https://www.mdpi.com/2072-4292/15/1/181)
also show how a mapped polygon can contain several working units.
[Mowing detection with Sentinel-2](https://www.mdpi.com/2072-4292/18/11/1778)
uses temporal evidence. Three dates give only weak indications of cutting.
Near the lake, in local metres E4600–5300 and N−3100 to −1500, the
9,129 mapped, observed sites below 20% canopy had mean NDVI 0.559,
0.841 and 0.733 on 6 June, 1 July and 26 July. South of N−2340 and east
of E4920 within that area, July means fell from 0.819 to 0.668.

## Reconstruction and rendering

1. Rasterize the compound N50 polygons at Sentinel cell centres, preserving
   holes. The southwest terrain node is E358720 N6824520 in UTM 32N.
   Of these centres, 116,865 in 174 faces overlap nonempty vegetation data.
   Link four-neighbours in the same face using NIR and NDVI from the three
   dates. Apply a [Felzenszwalb–Huttenlocher merge test](https://www.cs.cornell.edu/~dph/papers/seg-ijcv.pdf#page=9)
   and a second pass for similar small regions. This gives 780 candidate
   management units with median area 0.895 ha, including low-confidence ones.
2. Apply the [grass sensor fit](../plots/README.md), a robust group mean
   and within-group residuals. Use the high-vigour July canopy as a green
   endmember for summer regrowth, preserving measured luminance. Suppress
   tree cover and mix in compacted substrate at bright, low-vigour sites
   within four cells of agriculture. Buildings, roads and vegetation
   remain separate. The [lidar plots](../plots/README.md) retain priority.
3. Estimate a signed margin, assigning opposite signs across 84% of
   internal edges by length. Some short margins disappear. Infer a pass
   along each unit's long axis with an assumed width of 2.74–3.42 m.
   Use [directional grass reflection](https://turf.umn.edu/light-reflection-and-mowing-patterns)
   and a narrow, mean-subtracted residue. Add projected pixel variance
   to its width variance before sampling. Fade unresolved passes and
   reject mixed headings. Coverage, working directions and regrowth are
   estimates. The available data cannot establish individual mowing dates.
4. Append a 1120 × 1200 RGBA8 block with four mip levels to the lidar texture,
   7,140,000 extra texel bytes on Olden. A 256² directory selects paired
   160 m pages of premultiplied reflectance and pattern data, each with a
   20 m border. A missing page costs one fetch. Close fields can require
   three more. Only the 10 and 20 m levels are sampled for this layer.
   Fine cut detail is omitted in mirrors. The grass BRDF, light, normal
   variation, wind and atmospheric scattering operate at render time.

## Checks

Native 1920 × 1080, single island, route 7 chase at 2 s. A pale pixel has
all RGB codes above 140 with range under 52. This diagnostic counts bright
neutral patches in fixed crops and makes no material classification.

| Build | Left (0, 744) 440 × 336 | Right (1460, 775) 460 × 305 | Land GPU, one frame |
| --- | ---: | ---: | ---: |
| 56196c0 | 0.71% | 26.31% | 3.55 ms |
| 118a3ce | 0.68% | 26.09% | 3.77 ms |
| e306281 | 0.00% | 0.00% | 3.53 ms |

Over 24 game frames at 60 Hz on a shared Radeon 780M, mean land time was
4.64 ms at 118a3ce and 4.93 ms at e306281. Median total GPU time including
capture was 15.75 and 16.54 ms. The short runs include cold frames and
other passes varied too. The timings do not establish a speedup. At 10 Hz
in the lower right crop (1470, 796), 440 × 270, swaths and margins follow
the ground past individual tree shadows for this short segment.

Relative to 118a3ce, pixels changing by over five codes in any channel
were 0.32% and 0.29% on route 1 at 4 s from the cockpit with glasses off
and on, 0.073% on route 2 chase at 5 s, and zero on route 4 chase at 7 s.
The strongest changes in the first three views occurred at pale ground
exposures. These are spot checks over single islands.

The page audit checks 1,289 entries, 4,046 matching joins across both scales
and empty overlaps at missing neighbours. Packed support is 10.495 km² at
10 m, changing by 0.047% at 20 m. The existing GPU test still agrees with
the lidar CPU samples to 0.0028 maximum absolute difference, including alpha.
It also tests the 1 × 1 empty resource. The new layer is checked by the
page audit and game captures.

The same atlas also holds a [separate gravel survey](quarries.md) in
previously unused texels. Its directory uses B. The [2022 refresh](recovery.md)
also updates the vegetation inputs where farm and extraction boundaries
meet. The meadow audit still finds 1,289 entries and 4,046 matching joins.

## Inputs and reproduction

Adapted [N50 Kartdata](https://kartkatalog.geonorge.no/metadata/uuid/ea192681-d039-42ec-b1bc-f3ce04c189ac)
© Kartverket, [Stryn SOSI archive](https://nedlasting.geonorge.no/geonorge/Basisdata/N50Kartdata/SOSI/Basisdata_4651_Stryn_25832_N50Kartdata_SOSI.zip),
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), accessed 2026-12-31.
Contains modified Copernicus Sentinel data 2018 and 2022. [L2A COG archive](https://registry.opendata.aws/sentinel-2-l2a-cogs/),
[licence](https://ewds.climate.copernicus.eu/licences/ec-sentinel) and
[terms](https://dataspace.copernicus.eu/terms-and-conditions). Scene IDs
and byte ranges are selected by `fetch.py`. The builder verifies the
archive hash, georeferencing and compressed tile digest. See also
[vegetation credits](../../assets/SOURCES.md). This is a fictional terrain.

Run from the root with curl, zstd, Python 3, NumPy, SciPy, tifffile,
imagecodecs and Pillow. Allow sparse files in the download cache.
The builder now includes the [Kartverket terrain windows](quarries.md)
for gravel sites. The reference build uses NumPy 1.26.4, SciPy 1.17.1,
tifffile 2026.3.3 and zstd 1.5.5.
The EFM2 packed atlas has SHA-256
`0bc399a60c1367e48a938a3293ded2414b4c3e6e8cc7e1667300e252c27293d4`.
The intermediate Olden vegetation map after the quarry refresh has SHA-256
`1e031ec3ca080f0ff62bec672d52a2bc83c3d4bb32222ec77bef2e9d44d8a52d`.
If regenerating the base vegetation, use the result of `refresh.py` as
`assets/olden.veg` before running `build.py`. On the published survey the
refresh is idempotent. Apply the [coast transfer](../geology/coastfit.md)
to the intermediate base maps after this step. It leaves the quarry
windows unchanged. On final assets the refresh alone reproduces
`assets/olden.veg` because those windows have already been refreshed.
Floating point and zstd versions may change the output bytes.

```sh
python3 research/lowland/fetch.py
python3 research/lowland/refresh.py
cmp .cache/lowland/olden.veg assets/olden.veg
python3 research/lowland/build.py
cmp .cache/lowland/olden.plots.meadow.zst assets/olden.plots.meadow.zst
make -s -j2 -f Makefile -f research/plots/lab.mk build/fly build/plots-gpu
tools/validate build/plots-gpu
tools/validate build/fly --size 1920x1080 --single --mute --route 7 --mount chase --start 2 --capture .cache/lowland/current.png
python3 research/lowland/check.py .cache/lowland/current.png
build/fly --size 1920x1080 --single --mute --route 7 --mount chase --start 2 --fps 60 --seconds .4 --film .cache/lowland/current.mp4
```
