# Resolving the cut field at Kerrville

In [the pilot's arrival](https://youtu.be/SvJ_o_QdmI0?t=131), groups of
shoots break up the strip above the receiver. The pixel at (1600, 805)
projects onto about 29 × 159 mm of ground. This already averages
over many leaves. In `c5ba391` the [near blades](sward.md#resolved-tips-in-low-flight)
were fully filtered out here, leaving larger patches and streaks from
the lower layer. At seven metres above a nearby lawn the same gap left
only soft dots.

## Roots, light and filtering

[Texas A&M](https://rangeplants.tamu.edu/plant/buffalograss/) describes
5–6.4 cm internodes on spreading runners of a local short grass.
[Cut height](https://tpwd.texas.gov/wildlife/wildlife-diversity/wildscapes/buffalograss/)
and [shoot orientation and occlusion](https://ris.utwente.nl/ws/portalfiles/portal/480138212/032702_1.pdf)
affect the light returned by a stand. Species, growth stage and cutting
history at the airport are unknown. Use estimated spacings of 31, 9.2 and
3.1 cm for clusters, groups of nodes and tufts. The same geometry is
visible to both cameras.

Following the separation of discrete particles and the underlying layer
in [Xu et al.](https://onlinelibrary.wiley.com/doi/10.1111/cgf.70387), vary the occupied
standing area and the flattened litter below it in opposite directions.
An isolated ellipse at every root left a pattern of pinholes in free
views. Instead use overlapping tilted profiles on triangular cells,
drawing on [Gustavson and McEwan](https://www.jcgt.org/published/0011/01/02/paper-lowres.pdf).
With displacement r in units of root spacing, each root contributes

`max(0, 1 − 4 |r|² / 3)² (z + tilt · r)`.

Height and slope vanish at √3/2, the shortest distance to an omitted
vertex. Limit the older jittered patches at their corresponding boundary
of 0.58 cells. Project the height of each group along the ray before
placing the smaller shoots. The directional derivative toward the sun
changes the intercepted direct flux. Diffuse sky and visibility from
the shadow atlas remain separate. The correlated part of the solar
path to the litter falls off with its squared displacement from the view.

Run `python3 research/traveler/shoots.py` for the variance calculation.
At a vertex only its own tilt contributes to slope. Equating the slope
variance there with its spatial mean gives a tilt range of ±1.478.
This reduces the imprint of the lattice. For profile F and an
orientation-averaged footprint covariance P, the small-footprint RMS
transfer is approximately `exp(−0.5 E[Fx²] / E[F²] trace(P))`.
The exponents for density and slope are 3.85 and 8.72. Slope variance
adds 0.0093 then 0.0324 times the squared viewing slope to the relative
footprint of finer groups. At large footprints a smooth cutoff bounds
the work. The approximation loses some directional contrast at grazing
angles. Individual shoots have no geometry outside the terrain silhouette.

The visible and infrared [ground fields](ground_cover.py) indicate
broken cover where the 2 m signal diverges from its 8 m average. The
sign of the visible difference carries extra information. Use it to
vary the exposed substrate, with an estimated gain of eight and a soft
limit of ±30%. Applying extra contrast to the whole plant increased
estimated low-angle Y′ error from 5.72 to 5.93 codes on 55,872 surveyed
grass tiles. In the selected model a gap in the compressed straw has
to admit both rays. For zenith angle θ, the estimated 12.1 mm RMS
height displaces a ray by 12.1 tan θ mm. The small-shift autocorrelation
of the 92 mm groups gives `exp(−0.067 tan² θ)` overlap. Use the existing
roughness limit on the secant and integrate over the hemisphere for
the diffuse overlap of 0.852. This separable model neglects correlation
when the two paths coincide. The largest channel in the uniform-patch
[direct reflectance check](verge.py) was 0.747 at maximal ground
contrast. This check spans five growth states under the airport sun.

## Overhead checks

Compare the four-band [August 2024 USDA NAIP tile](https://planetarycomputer.microsoft.com/api/stac/v1/collections/naip/items/tx_m_2909908_nw_14_060_20240820)
with orthorectified free-camera views looking down from 271 m on the
runway centreline. For example, with `tile` pointing to the GeoTIFF,

```sh
build/traveler-probe field.png 13 3 1920 0 1 0 515 271 0 -90 51
PYTHONPATH=. python3 research/traveler/sward_view.py "$tile" 515 field.png
```

Use the half-metre grid and 2 m high-pass statistic from [sward.py](sward.py).
Exclude the strip, mineral surfaces, low sky access, water and missing data.
Project with the elevation survey and smooth the render by an estimated
0.32 m before resampling. Divide the high-pass SD by mean Y′ because the
two acquisitions use different exposures. Spectral response and sun
angle still differ. The ground asset also uses the aerial survey, so
this checks how much structure survives the processing and shading.

| Distance down the strip | Samples | Earlier | New | NAIP |
| --- | ---: | ---: | ---: | ---: |
| 120 m | 150,676 | 1.81% | 2.39% | 2.46% |
| 515 m | 158,854 | 1.76% | 2.39% | 2.85% |
| 849 m | 100,722 | 1.91% | 2.51% | 2.93% |

At 515 m the 1 m correlation along the strip rose from 0.29 to 0.45,
close to the survey's 0.46. Across the strip it rose from 0.25 to
0.32 against 0.22. Narrower, stronger clumps improved that comparison
but increased error in motion.

## Flight checks at 1920 × 1080

Compared `c5ba391` with `6b196ba` over the same [930 frames](compare.py).
Use the [land masks](gaps.py) on 4 × 4 pixel cells. Sample every fifth
frame and the next. In an instrumented render, keep 24 × 24 tiles with
all 36 centres on unobstructed grass within 360 m. Require grass fraction
above 0.955, sky access above 0.90 and beam visibility above 0.98.

| Mean absolute errors | Earlier | New |
| --- | ---: | ---: |
| RGB, whole film | 7.071 | 7.058 |
| Change in Y′, whole film | 3.589 | 3.584 |
| Y′, 42,418 grass tiles | 5.86 | 5.72 |
| Change in Y′, those tiles | 2.96 | 2.93 |
| Y′, grass in the eight check windows | 6.26 | 6.07 |

At 13 s the 370 × 85 crop starting at (1454, 762) gained detail. After
subtracting a 4 px Gaussian mean, Y′ SD rose from 1.30 to 1.55 against
2.30 in the recording. In the lower right from frames 325–444 the
median within-tile SD rose from 2.17 to 2.29 against 3.14. Local frame
difference error rose from 4.91 to 5.00. Over all grass tiles the median
SD fell from 1.89 to 1.83 against 2.43. Reprojecting 1.35 million cell
centres 66 mm above terrain to the next pose gave mean absolute changes
of 1.620 and 1.618 versus 2.438 in the recording.

Two low free views use probe arguments `13 3 1920 0 1 173 186 7 78 -6 41`
and `13 3 1920 0 1 235 882 8 -5 -12 47`. Set the fourth argument to 1
for F4. In 30-frame turns at 0.034° per frame, reproject the previous
image by camera rotation with bicubic filtering. In the foreground
(1188 × 336 pixels), the mean per-frame 95th percentile absolute Y′
change rose from 1.10 to 1.69 codes in the first view and held at
3.55 in the second.
Fine detail can still shimmer in the first view.

On a Radeon 780M with Mesa 25.2.8, warm up for 32 draws and alternate
ABBA and BAAB at successive poses. On 316 draws from frames 210–444
the airport pass averaged 1.426 and 1.477 ms. The first free view
averaged 1.649 and 1.789 ms on 128 draws.
Three longer projected leaf groups raised the
latter cost difference from 0.14 to 0.25 ms with little extra detail.
The selected shader retained eight waves per SIMD with zero spilled
registers, including in a separate check with tree stem shadows.
