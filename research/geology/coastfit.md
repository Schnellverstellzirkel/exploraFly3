# Land cover on the fictional Norwegian coasts

## Why a June snow patch reached sea level

[Coast construction](../../tools/coast.cpp) lowers the outer belt of the
islands into the sea. The [cover bake](../../tools/cover.hpp) used this
new height in the crown regressor, but the original satellite spectra
still described mountains. In Fjord, at east 2,213.5 m and north
−17,369.7 m, 1,114 m of surveyed elevation became 111.4 m. The June
snow fraction was .867. The July vegetation index was .030 and the
predicted canopy was zero. At east 1,928.3 m and north −17,499 m, the
same snow fraction survived a fall from 1,348 m to 18.1 m. Elsewhere,
dark water samples from level mountain lakes produced kilometre-long
mineral surfaces inclined by more than 20°.

Compare the following native crops on [Geirangerfjord from a ship](https://commons.wikimedia.org/wiki/File:View_from_ship_of_Geirangerfjord,_Norway.jpg)
(596 × 415 at 390,230), [a wooded shore](https://commons.wikimedia.org/wiki/File:Geirangerfjord_10_2018_3354.jpg)
(720 × 512 at 50,1010) and [the harbour](https://commons.wikimedia.org/wiki/File:Geiranger_Fjord_Norwegen.jpg)
(680 × 520 at 950,1730). Together with the [2012 panorama](https://commons.wikimedia.org/wiki/File:Geirangerfjorden.webmhd.webm)
at 10–18 s, these show stands reaching the water, open strips and exposed
rock interleaved with woodland on steep ground. The camera pan reveals a
sharp change in cover at cliffs and snow farther up. Season, exposure and
viewpoint differ. The images informed visual checks only.

## Joint transfer

[Coherent multi-layer synthesis](https://perso.liris.cnrs.fr/eric.galin/Articles/2017-landscape-synthesis.pdf)
and [ecosystem simulation at landscape scale](https://doi.org/10.1145/3842499)
motivate treating terrain and habitat together. A generative patch method
could transplant settlements and field patterns. A growth simulation
would need climate and disturbance histories unavailable for these
islands. [coastfit.cpp](coastfit.cpp) instead learns conditional
distributions from each island's own terrain. The existing stand model
remains responsible for individual trees.

1. Compare mean heights at each 10 m survey centre before and after the
   coast operation, correcting the Fjord and Olden datum by 2.5 and
   34.05 m. Keep every cell outside the coast generator's domain, fully
   submerged cell, and every cell lowered by at most 20 m unchanged.
   Include mixed land / sea footprints. A dark, level lake with no signal
   can supply a new dry slope after the warp. Reset its spectral ranks
   there. Preserve empty cells still level in both grids.
2. Fit from elevations above 4 m changed by less than .1 m, excluding
   level terrain below 1.2° and one in seven 800 m blocks for comparison.
   This leaves 5,653,053 Fjord and 5,783,906 Olden samples. Each 4-bit
   channel has a cumulative histogram. Interpolate between 80 m altitude
   and 15° slope bins. Pool nearby bins where support is sparse.
3. Estimate snow by elevation, slope and the north component of the
   surface normal. Cap the result at the measured June support. Estimate
   greenness conditional on snow, then crown cover conditional on
   greenness. For canopy, the source regression already used the changed
   terrain. Estimate brightness from altitude, greenness and the greater
   of snow and canopy. A small snow estimate on flat low ground can
   select an extremely barren spectral class. Trim the upper tail of the
   snow rank from the 99.8th percentile to the 98th for large transfers
   near sea level. Also discount the sparsest vegetation ranks on gentle,
   unbroken slopes, where valley-floor analogues include paved areas.
4. A single observed code spans a range of ranks. Select a rank inside
   that interval using spatially correlated fields at scales from 10 m
   to about 710 m. Modulate them by convexity over 20, 80 and 240 m.
   Fade between the source percentile and this field over 100–750 m of
   lowering. Correct the intermediate distribution by integrating the
   probability mass of each blended interval. Apply the result through
   the destination inverse distribution. Fade the correction itself in
   over 20–180 m. This retains measured structure for small changes and
   breaks ties even on nearly uniform glacier interiors.
5. The [Norwegian treeline review](https://link.springer.com/article/10.1007/s10980-018-0670-8)
   and [western snowline gradients](https://doi.org/10.1080/04353676.2024.2321426)
   caution against a single height cutoff. Reduce the odds of dense stands
   near open sea and on smooth, extensively ice-covered source terrain.
   Use symmetric exponential filters of about 280 m for ocean exposure
   and 140 m for persistent bright cover. [Sea salt effects](https://doi.org/10.1093/forestry/75.2.171)
   and [Norwegian glacier foreland observations](https://www.sciencedirect.com/science/article/abs/pii/S0341816215300709)
   motivate the direction of these adjustments. The weights and length
   scales are modelling choices. The two dates cannot establish ice age,
   soil history, wind direction or the species growing at a changed site.

The same packed words drive ground materials, reflection, vegetation
placement and canopy. No shader path, extra texture, per-frame fitting or
new source download is required. The species atlas still supplies its
existing mixture where there was no measured forest.

## Reproduction

The inputs adapt terrain and canopy from © Kartverket under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) and contain
modified Copernicus Sentinel data from 2018 and 2022. See [specific
sources, licences and modifications](../../assets/SOURCES.md). The
normal upstream terrain build uses [tools/dtm](../../tools/dtm) and
[research/geology/rebuild](rebuild). Retain the intermediate
`.cache/geology/{fjord,olden}-h.f32` grids. The upstream cover build uses
[tools/lidar](../../tools/lidar), [tools/sentinel](../../tools/sentinel),
[early](early), [vegetation.cpp](../../tools/vegetation.cpp) and the
[Olden quarry refresh](../lowland/README.md), in that order. Apply this
step once, after refreshing Olden. The intermediate grids can also be
recovered directly from the pre-transfer revision.

From the project root, use a C++20 compiler, libtiff headers, libzstd,
the zstd CLI, Python 3 and NumPy. [coastfit.py](coastfit.py) verifies the
input hashes and independently checks the changed footprint. It rejects
a second transfer of the finished survey. Omit `--model` to audit
existing output, for instance with `assets` as the second directory.

```sh
d=.cache/coastfit
mkdir -p "$d/base"
git show 9342632:assets/fjord.veg > "$d/base/fjord.veg"
git show 9342632:assets/olden.veg > "$d/base/olden.veg"
make build/engine/heights.o
g++ -std=c++20 -O3 -ffp-contract=off -Iengine research/geology/coastfit.cpp \
    build/engine/heights.o -lzstd -o "$d/coastfit"
python3 research/geology/coastfit.py "$d/base" "$d/revised" --model "$d/coastfit"
cmp "$d/revised/fjord.veg" assets/fjord.veg
cmp "$d/revised/olden.veg" assets/olden.veg
```

Two runs reproduced identical files. The decoded SHA-256 digests are
`4d066049a6ea62f9a8f0d2892f056ee4a87e1cbd0d26dd92b389bfad32f46c69`
for Fjord and
`6875496d77263b6956a9f04943b6818b27d89e056e6704bd6117be7b441b47e3`
for Olden. Floating-point libraries and zstd versions may vary.

## Checks at 10 m and in flight

Of 33,554,432 words, 3,688,032 changed in Fjord and 2,869,815 in Olden.
All were inside the allowed footprint. No cell gained snow. Of 455,061
land centres below 200 m carrying at least 9/15 snow before the transfer,
455,014 had been lowered by more than 20 m. After transfer 68 remain,
47 protected and 21 lowered by 24.6–27.5 m. The two example locations
above now carry zero snow, vegetation indices .933 and .907, and canopy
fractions .760 and .640 respectively.

On slopes of 15–35°, compare the four marginal distributions for terrain
lowered by more than 150 m with held blocks on unchanged slopes. W1 is
the average of the four 1-D Wasserstein distances in normalized units.
These are environmental analogues, with no ground truth for the new coast.
The spatial checks informed the choice of correlation scales.

| Island and elevation | Changed / reference samples | W1 before | W1 after | Snow after / reference | Canopy after / reference |
| --- | ---: | ---: | ---: | ---: | ---: |
| Fjord 100–400 m | 764,070 / 68,169 | .3333 | .0229 | .000 / .001 | .596 / .657 |
| Olden 100–400 m | 591,605 / 61,545 | .3122 | .0152 | .000 / .000 | .540 / .592 |
| Fjord 950–1300 m | 139,451 / 167,544 | .1743 | .0075 | .235 / .250 | .001 / .001 |
| Olden 950–1300 m | 112,369 / 107,650 | .2671 | .0156 | .203 / .246 | .001 / .000 |

For the low Fjord band, the square root of the semivariance of canopy
10, 30, 100 and 300 m east is .088, .147, .207 and .242 against .085,
.139, .190 and .224. Olden is more variable at .108, .171, .232 and .270
against .085, .139, .196 and .228. Upper Olden also retains too little
snow on average. These comparisons do not validate local succession.

```sh
make build/look
export EF3_OUTCROP=8
build/look .cache/south.png 290.91720133 -18738.34363692 25.61335617 83.70240541 1.54055008 -0.77655756 193.1 51.4 35.30100320 2194 168 9.35 758 assets/fjord.efh
build/look .cache/approach.png 1630 -18030 176 50 -11 0 193.1 51.4 40 1920 168 9.35 1080 assets/fjord.efh
build/look .cache/east.png 19140 -11320 224 -87 -9 0 148.2 39 36 1920 168 9.35 1080 assets/olden.efh
build/look .cache/gully.png 4840 3980 900 -11 -14 0 193.1 51.4 31 952 168 12 880 assets/olden.efh
```

Use the top-left 1014 × 524 of the first frame. In the 850 × 106 strip at
0,310, pixels with all three 8-bit channels above 215 numbered 4,252 at
`56196c0`, 3,902 at `118a3ce`, 3,320 at `9342632` and zero after transfer.
The last two crops were also identical to their corresponding runs at
`EF3_OUTCROP=0`. Use 980 × 540 at 440,292 in the second and third frames.
In the Olden east crop 63.4% of pixels exceeded that threshold before
transfer and none after. In the gully, which retains a measured snow
deposit, the entire PNG was identical. In 1920 × 1080 route 7 chase captures
at 2 s the pre-transfer comparison differed in 25 and 32 pixels across
two runs. Repeated post-transfer frames differed in 25 pixels with a
maximum difference of six codes, also the worst case across builds.

The following AMD 780M Vulkan timestamps use the renderer at `9342632`,
six warmup frames, then 24 frames at 24 Hz, fixed camera orientation and
`EF3_OUTCROP=8`. Velocities are east, north and up in m/s. The last view
starts at (18200, −11500, 54) with heading −83°, pitch −4°, roll 0° and
40° vertical field of view. All three use the illumination in the first
command. Report total median and p95 in ms. The forest column sums the
GPU timers labelled forest and reports their median.

| View | Velocity | Total before | Total after | Forest before → after |
| --- | --- | ---: | ---: | ---: |
| South, 2194 × 758 | 18, 36, 1 | 9.66 / 10.44 | 9.54 / 10.44 | .53 → 1.01 |
| Approach, 1920 × 1080 | 34, 27, 2 | 12.49 / 12.74 | 16.21 / 16.74 | 2.76 → 6.54 |
| Low Olden, 1920 × 1080 | −15, 32, 2 | 9.92 / 10.43 | 16.21 / 16.80 | .01 → 6.90 |

Forward/backward Lucas–Kanade tracking in the middle terrain strip kept
9,200, 9,200 and 9,179 of 9,200 attempts after transfer at a .75 px
round-trip limit. The p95 change of tracked 3 × 3 patch luminance was
3.0, 2.8 and 1.9 codes. This tests short, straight passes only.

The two packed files grew by 440,543 bytes combined. The median time
to load both surveys was 56.4 ms before and 54.0 ms after in eight
alternating warm-cache samples per build with [resident-cost](../resident/cost.cpp).
The small difference is within run-to-run variation. More visible trees
raise rendering cost on these approaches. Enumerating all pages with
`build/crowns-pages full` yields 56,424,331 trees across the islands,
up from 39,219,826. The maximum stays at 1,592 per Fjord page and 1,699
per Olden page, preserving 552,391 directly measured crowns.
`build/forest-pages`, `build/shoreflora_chart`, `build/villages`,
`build/resident-cover assets/tafjord.efh assets/tafjord.veg` and the
[holding clearance tests](../villages/holdings/README.md) passed.
