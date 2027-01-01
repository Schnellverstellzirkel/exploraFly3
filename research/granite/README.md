# Reflectance and relief on distant Norwegian crags

The 5.7 km crag in the north view looked mottled even before lighting.
At a median footprint of 3.87 m, the game multiplied mineral variation
from the 177 m bed by an enlarged copy spanning 1,127 m. As the pixel
expanded the second copy got stronger. The broad stains survived shifts
of the light. The joint edges, which should produce directional contrast,
lost definition in trilinear filtering.

## Measuring the pigment separately

[Topographic correction with shadow compensation](https://journals.plos.org/plosone/article?id=10.1371/journal.pone.0347784)
illustrates the uncertainty in mountain reflectance. Use the well
illuminated subset of the [existing spectral study](../geology/reflectance.py)
and its flat correction for bare surfaces. In the 26 July 2018 scene
the selected 83,255 Fjord and 100,379 Olden pixels have median linear
RGB (.1424, .1331, .1131) and (.1516, .1432, .1227). Contains modified
Copernicus Sentinel data (2018). Heights adapted from © Kartverket
under CC BY 4.0. See [source details](../../assets/SOURCES.md).

Measure how rapidly that reflectance changes on similar surfaces.
[variogram.py](variogram.py) reports the square root of the semivariance
of log green, or RMS log ratio divided by √2. Require normals with
dot product above .98 and vegetation indices within .05 for each pair.
In the engine use the first material capture for masks, normals and
reconstructed world positions across all versions. Restrict to 2.5–8 m
footprints with little snow, standing canopy or tundra. Bin horizontal
distances from .82 to 1.25 times each lag. North has 3,034 pairs at
10 m and 805 at 80 m. Lift is a second, elevated view held out of the fit.

| Surface | 10 m | 20 m | 40 m | 80 m |
| --- | ---: | ---: | ---: | ---: |
| Fjord survey | .076 | .101 | .125 | .144 |
| Olden survey | .077 | .111 | .147 | .180 |
| North, 7cd905c | .366 | .404 | .403 | .404 |
| North, pigment alone | .086 | .105 | .124 | .144 |
| North, both changes | .093 | .111 | .130 | .147 |
| Lift, 7cd905c | .401 | .460 | .480 | .440 |
| Lift, both changes | .105 | .131 | .153 | .177 |

The survey samples a 10 m grid at higher elevations, excluding steep
walls and deep shade. The engine includes steeper ground and packed
vegetation indices. Short lags retain excess variation. A pointwise
inversion from this survey would be unreliable.

[Lutz et al.](https://onlinelibrary.wiley.com/doi/full/10.1111/cgf.70355)
use local statistics to control synthesized detail. Here the low-frequency
mean comes from the two measured medians and the existing per-cell
reflectance correction. Modulate that mean by .62 times the centred
relief of the larger bed where available. Retain the detailed mineral
colour with weight `.10 + .90 / (1 + 2 max(0, pitch - .5)²)`.
These are empirical coefficients fitted to the north variation over
10–80 m. The floor retains a little local mineral identity. The curve
and its first derivative meet the original response at half a metre.
The 1,942 exposed crag samples change from .159 ± .080 to .144 ± .038
in green albedo. Direct sunlight and sky response remain separate.

## Correcting the footprint of the slopes

[Han et al.](https://www.cs.columbia.edu/cg/normalmap/) connect normal
filtering with the distribution of unresolved directions.
[Pharr et al.](https://research.nvidia.com/labs/rtr/publication/pharr2024stochtex/)
show why filtering before shading can bias the final appearance. Use
deterministic filtered samples here, then check the *shaded* result
against spatial integration including a quarter-pixel movement.

[filter.py](filter.py) compares trilinear sampling with a 6 × 6 estimate
of the area mean on the shipped slope pyramid at 4,096 random positions.
At a 4 m pitch the bed and wall biases move from +.085 and +.445 to
−.345 and −.455 levels. RMS vector errors fall from .060 and .145 to
.046 and .050. Errors in the quarter-pixel difference fall from .049
and .089 to .047 and .047. Some smaller footprints trade a little
motion accuracy for detail. The corrections ease in over .55–2.2 m.
Reduce the combined gradient by up to 28% to stay near the
[measured slope targets](../geology/README.md#normal-transfer). The
slope and relief samples also inform deposition in mixed terrain.

| Pitch | Measured cliff / shelf | 7cd905c | Both changes |
| --- | ---: | ---: | ---: |
| 2 m | 18.8° / 12.4° | 17.41° / 10.16° | 15.88° / 8.89° |
| 4 m | 15.8° / 10.5° | 16.87° / 11.40° | 15.78° / 10.29° |
| 5 m | 14.5° / 9.7° | 15.62° / 10.40° | 14.56° / 9.55° |
| 10 m | 9.2° / 6.45° | 10.29° / 6.79° | 9.89° / 6.50° |

These are material angles at view cosine .95. The geometric contribution
grows at close range. Recheck the combined budget when increasing terrain
resolution. In the 320-case Vulkan geology test including overhangs,
RMS against 4 × 4 shaded integration changes from .02634 to .02540 and
motion RMS from .01374 to .01354. Mean bias changes from +.00017 to
−.00086. The Olden close wall crop (440, 85, 506, 450) is unchanged
pixel for pixel. The water patch test passes with the reflected material.

## Photography, motion and cost

The [face](https://commons.wikimedia.org/wiki/File:Geiranger_fjord,_face_in_the_vertical_cliffs.jpg),
[wall](https://commons.wikimedia.org/wiki/File:Geiranger_fjord,_vertical_cliffs.jpg)
and [blocks](https://commons.wikimedia.org/wiki/File:Geiranger_fjord_rocks_and_vegetation.jpg)
photographed by Szilas at Geiranger show coherent slabs with short local
breaks. Estimate scale in [Oldedalen from Hoven by Simo Räsänen](https://commons.wikimedia.org/wiki/File:Oldedalen_from_Hoven,_Stryn,_Vestland,_Norway,_2025_May.jpg)
using the photo position (UTM 32N 385971, 6863287, 997 m) and the 10 m
Olden terrain. Fit four ridgelines at ranges up to 8.25, 15.5, 20 and
38 km with a robust vertical loss. This gives an effective focal length
of about 15,082 pixels, heading 186.589°, elevation −2.871° and screen
horizon slope −.00913. [photo.py](photo.py) intersects the rays and
area-resamples the crops to approximately 3.87 m per pixel.
[Contrast bands](../uplands/bands.py) are display gray RMS at σ .84 px
and successively doubled scales. The last two bands include a √2 factor.

| Image or build | RMS1 | RMS2 | RMS4 | RMS1 / RMS4 |
| --- | ---: | ---: | ---: | ---: |
| Hoven, 4.94 km, 44 × 25 | 10.40 | 7.64 | 6.89 | 1.51 |
| Hoven, 15.79 km, 133 × 84 | 5.57 | 4.54 | 4.46 | 1.25 |
| Hoven, 12.19 km, 95 × 37 | 7.45 | 5.95 | 5.69 | 1.31 |
| North, 56196c0 | 8.61 | 10.80 | 11.51 | .75 |
| North, 118a3ce | 8.54 | 10.74 | 11.52 | .74 |
| North, 7cd905c | 9.12 | 11.28 | 11.95 | .76 |
| North, pigment alone | 6.04 | 6.97 | 7.49 | .81 |
| North, both changes | 7.40 | 6.83 | 6.98 | 1.06 |
| Lift, 7cd905c | 11.40 | 13.38 | 14.62 | .78 |
| Lift, both changes | 10.15 | 9.14 | 8.99 | 1.13 |

The game still has less fine contrast relative to broad structure. The
smallest photo crop has only 1,100 pixels, and air path, perspective,
camera sharpening and sun differ. North mean gray stays 127.3 → 127.2.
With the sun at 122° / 31° and 282° / 14°, its RMS4 goes from 7.66
to 6.53 and 7.34 to 3.65. The 1080p F4 reservoir crop (1350, 295,
560, 330) changes from 4.05 / 7.45 / 10.16 to 2.95 / 5.42 / 7.71.

At 140 m/s, measure forward and reverse Lucas–Kanade tracks over four
frames spaced 1/15 s apart. The north crop (81, 257, 93, 55) tracks
100% at median travel 1.42 px. Registered RMS is 3.90, 3.74, 3.79,
2.87 and 3.55 codes in table order. Lift (31, 281, 242, 178) tracks
over 99.9% at 1.85 px with RMS 2.89, 2.85, 2.80, 2.41 and 2.78.
The final north residual per unit fine contrast rises from .59 to .72.
Finer sampling still carries a temporal cost. In [William Lewis's
F-15E low-level aerials](https://www.dvidshub.net/video/835450/f-15e-low-level-aerials)
at 1920 × 1080 and 59.94 Hz, frames 1528, 1532, 1536 and 1540,
crop (1410, 520, 357, 182) gives 4.94 / 6.43 / 5.93 contrast, 97.4%
tracked, 14.61 px travel and 3.95 residual. That Nevada slope has
sparse shrubs and much faster image motion.

No new texture fetches, assets or host work. On Radeon 780M RADV,
32-frame median land times in ms for north, lift and close wall are
3.79 / 4.47 / 4.78 before and 3.82 / 4.46 / 4.79 after. The valley
went from 7.36 to 7.87. Three interleaved 53-frame runs without readback
gave valley medians 3.54–4.21 before and 3.80–4.10 after. Clock variation
on this shared system prevents a reliable estimate of a small cost.

## Replay

From the repository root, use the local inputs of the geology study for
the survey and photo runs. The material comparison takes matching probe
files, baseline first. The examples below use Bash.

```sh
make -f Makefile -f research/color/lab.mk -f research/uplands/probe.mk \
    build/look build/color-probe build/uplands-probe build/geology build/waterpatch build/fly
tools/validate build/geology
tools/validate build/waterpatch
north='290.91720 -18738.34364 25.61336 83.702405 1.540550'
lift='550 -15800 940 112 -6'
lens='193.1 51.4 35.301003 2194 168 9.35 758'
tools/validate build/look north.png $north -.776558 $lens assets/fjord.efh
tools/validate build/look lift.png $lift -4 $lens assets/fjord.efh
tools/validate build/look wall.png 4610 5120 542 51.26 -43.3 0 193.1 51.4 40 1120 168 12 700 assets/olden.efh
tools/validate build/color-probe vatn north --material --stride 2 --look $north -.776558 $lens
tools/validate build/color-probe vatn lift --material --stride 2 --look $lift -4 $lens
tools/validate build/uplands-probe move fjord $north 193.1 51.4 1536 32 140 8
tools/validate build/uplands-probe valley fjord -6975.78 -5372.67 1597.65 -2.38783 -33.617 245 49 1536 53 125 0
tools/validate build/fly --route 8 --mount cockpit --glasses --start 2 --single --size 1920x1080 --capture f4.png
python3 research/uplands/bands.py 171 93 152 100 north.png
python3 research/uplands/bands.py 110 155 250 195 lift.png
python3 research/uplands/bands.py 81 257 93 55 move/{0,8,16,24}.png
python3 research/granite/filter.py
python3 research/granite/photo.py hoven.jpg
python3 research/granite/variogram.py
python3 research/granite/variogram.py north base/north.f32 north.f32
python3 research/granite/variogram.py lift base/lift.f32 lift.f32
```
