# Locating the banked mountain photograph

The 719 × 1280 JPEG `1000154368.jpg` has no usable location, lens or time metadata.
Its moving map, two lakes and several successive mountain profiles agree on a
view northwest over Nibba in Tafjordfjella. The glider is looking along the
shoulder toward the south side of Landversbreen, with Tjønna in the basin and
Storfjellet farther away. The original fjord island ends west of this position.
The added survey uses measured heights and spectral bands. See
[CREDIT.md](CREDIT.md) for sources, licences and reconstruction.

| Quantity | Working estimate |
| --- | ---: |
| Eye, ETRS89 / UTM 32N | E 424966.3 N 6887654.2 m |
| Survey altitude | 2004.6 m |
| Eye in Tafjord game coordinates | (4526.326536, −7345.842029, 2002.083704) m |
| Vertical terrain clearance in game | 221.8 m |
| Grid heading, pitch, bank | 311.468782°, −3.329045°, +23.106735° |
| Focal length on the supplied raster | 566.119 px |
| Horizontal, vertical and diagonal fields | 64.833°, 97.011°, 104.720° |
| Equivalent focal length by equal 35 mm diagonal | 16.68 mm |

The digits reproduce a camera. They overstate the precision of the physical
location. The fit assumes a rectilinear, centred, square-pixel camera and
ignores canopy refraction, residual lens distortion, cropping and stabilization.
No image or image-derived texture enters the renderer. The original attachment
stays local. Only `chart.py`, `snow.py` and `solar.py` use the photograph itself.

## Independent geographic evidence

[Photo2Pano](https://cphoto.fit.vut.cz/photo2pano/) and its
[December 2026 preprint](https://arxiv.org/abs/2612.05452) estimate attitude and
field of view from a photograph and a rendered panorama at a supplied location.
Here even the location is unknown. The [interactive terrain geolocation work
of Tzeng et al.](https://www.cv-foundation.org/openaccess/content_cvpr_workshops_2013/W07/papers/Tzeng_User-Driven_Geolocation_of_2013_CVPR_paper.pdf)
motivates using interior terrain contours as well as an uncertain skyline.
The independent geographic cue available here is a navigation chart occupying
only about 130 pixels across. The [LX navigation manual](https://gliding.lxnav.com/wp-content/uploads/manuals/lx90xx-80xxUserManualEnglishVer900rev52.pdf)
illustrates configurable terrain displays. The instrument model, orientation,
scale and the relationship of the aircraft symbol to the display centre remain
unverified.

`chart.py` projects individual source sample positions through the measured
display quadrilateral. Its nominal 3:5 rectangle only supplies parameter
coordinates. The procedure masks readouts and overlays, estimates a coarse
terrain rank from green versus brown and treats a distinct blue patch as low
ground. It scores 21 logarithmic widths from 10 to 84 km and 60 rotations over
a 204.8 km square [Kartverket elevation export](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer)
around the two previously known Norwegian regions. The centre has to lie
over terrain above 750 m. Each trial uses spatial band-pass filtering, a local
contrast denominator and a masked FFT correlation. This is a proposal
heuristic informed by [masked FFT registration](https://iacl.ece.jhu.edu/proceedings/cvpr2010/papers/1815.pdf),
with a separate scoring stage for the map's unknown colour scale and hill
shading.

The raw FFT maximum was a **false match** at E382000 N6840400 on a 17 km
display. The correct neighbourhood ranked only 52nd and 22nd in the coarse
response. Regressing the display channels against elevation, squared
elevation, two slopes and squared slope put these two neighbouring scales
first and second among 1,260 proposals. Refinement of a projective chart model
at three smoothing scales gave E425079 N6887628 for its centre, width 45.66 km,
and a right edge direction corresponding to roughly 1° of map rotation.
Above 500 m, red minus green correlated .650 with elevation. Green correlated
.646 with the fitted palette and shading prediction. These are in-sample
figures. The final camera lies 116 m from the independent chart centre, about
a third of one original display pixel. Width, rotation and the navigation
pointer all have much larger uncertainties. The FFT sweep took 2.26 s and
the entire chart search 4.95 s in one restricted CPU run.

The [Kartverket central place-name register](https://ws.geonorge.no/stedsnavn/v1/punkt?koordsys=25832&nord=6891000&ost=423000&utkoordsys=25832&radius=5000&treffPerSide=500)
supplied geographic names. The names label nearby features. No place-name
points were used as precise three-dimensional photo correspondences.

## Geometry and uncertainty

In `marks.py`, 193 manual observations record approximate native pixel
positions on four terrain profiles and two lake boundaries. A camera ray
selects a horizontal bearing, with a different range interval for each layer.
The shoulder ends at 1.05 km, two successive foreground sections at 2.1 km
and 2.71 km, the middle ridge spans 4.1–9 km and the distant horizon uses
9.5–80 km of a separate 40 m survey. The vertical residual is the difference
in apparent slope times horizontal ray length in focal-pixel units. The two
lakes use distances to the projected edges of connected level areas near
1298.31 m and 1296 m in survey coordinates. The local solver minimizes a
soft-L1 loss over location, altitude, three angles and focal length. Scales
are 3 pixels locally and 7 pixels on the ambiguous, cloudy outer line.

`ridge.cpp` traverses crossed grid cells following
[Amanatides and Woo](https://www.cs.yorku.ca/~amana/research/grid.pdf). Within
one cell the ray height of a bilinear surface, relative to the observer and
with quadratic Earth drop, is a quadratic in horizontal distance t. For
H(t) = A + B(t−s) + C(t−s)² the derivative of H(t)/t has the sign of
sB − A + C(t² − s²). The implementation checks the first endpoint,
each cell exit and every interior maximum. This matters for saddles. A separate
oracle enumerates all grid crossings, samples three heights in each interval
and reconstructs its extremum. Across 1,632 synthetic cases including axial
rays, diagonals and out-of-grid origins, the largest slope discrepancy was
1.3e−15. A deliberate saddle peaked at 3.1623 m between grid crossings.
Against the analytic profiles, uniform 160 m steps over the 68 sky bearings
missed by up to .883 equivalent pixels, 40 m steps by .122 and 5 m steps by
.014. The CPU profile test is independent of the production triangular
terrain and its level of detail. The game's exact spherical drop differs from
the offline quadratic term by under .03 m at 80 km.

A start near the chart centre and a separate local start converged within
8 m horizontally, .39° in bearing and .38° in vertical field. Removing
an entire cue can move the solution farther. The following sensitivity
experiment starts near the fitted solution and refits with each group
omitted. These are correlated observations and local minima. The table
does not establish confidence intervals.

| Omitted group | Withheld median / p90 equivalent pixels |
| --- | ---: |
| Shoulder | 13.53 / 19.37 |
| Ridge | 5.82 / 12.15 |
| Middle | 2.81 / 8.75 |
| Lakes | 1.26 / 3.71 |
| Distant horizon | 6.24 / 13.23 |

The five refits span 35 m in easting, 48 m in northing, 25 m in height,
1.12° of bank and 1.94° of vertical field. Two reached the evaluation
limit. The nearest shoulder is especially important for translation.

## Panel and cockpit

The columns of the display homography after removal of lens intrinsics give
the approximate horizontal and downward directions of the instrument panel.
`panel.py` projects the inferred basis to a rotation via SVD. The panel tilt
relative to the aircraft remains unknown. This is particularly fragile
for small nearly frontal planes, as discussed in the
[IPPE paper](https://3dvar.com/Collins2014Infinitesimal.pdf). Assuming its
lateral axis is parallel to the wings and body pitch is zero gives body
heading 310.25°, bank 32.27°, camera yaw +2.81°, pitch −2.16° and roll
−9.18° relative to the glider. Varying pitch from −3° to +3° moves the
estimated heading from 308.35° to 312.14°. Perturbing all four corners by
independent 1.5 px Gaussian noise in 512 trials gives a 10th–90th percentile
body bank of 30.57°–33.68° and a relative roll of −10.33° to −7.49°.
Physical mounting position, hardware type, body trim and stabilization
cannot be identified uniquely from the photograph.

`view.cpp` inverts the game's launch trim at the measured eye and approximate
body attitude. The test aircraft used its true Wyvern cockpit seat, 125 m/s,
1,200 propeller rpm and 42.4% power. Its windshield and frame physically
mask portions of the terrain visible through the glider's bubble canopy.
The main comparison therefore uses the same eye with the aircraft hidden.

## Native terrain check

`depth.cpp` uses production Vulkan `Relief::draw` at 719 × 1280 and reads
the D32 buffer. `verify.py` reconstructs horizontal distances from reverse Z,
using pixel centres. It measures the nearest two-dimensional distance
from each observed point to an edge in the corresponding depth layer.
The lake diagnostic uses the two nearly horizontal terrain plateaus.
Water optics and final pixel colours have no role in this measurement.
These are fit diagnostics on the same features used for alignment.

| Feature | Points | Median / p90 / max px, density 320 |
| --- | ---: | ---: |
| Nibba shoulder | 10 | 1.12 / 2.46 / 6.02 |
| First foreground ridge section | 21 | 2.06 / 5.32 / 5.32 |
| Second ridge section | 23 | 3.04 / 4.96 / 6.02 |
| Storfjellet group | 42 | 1.80 / 5.59 / 7.83 |
| Upper lake | 15 | .50 / 2.06 / 3.91 |
| Lower lake | 14 | 1.12 / 2.06 / 2.50 |
| Island skyline | 68 | 6.98 / 19.78 / 33.68 |
| Wider survey skyline | 68 | 4.27 / 8.32 / 12.82 |

The largest miss is the outer skyline. Several influential peaks are
over 40 km away, beyond the island. In a separate geometry-only control,
`horizon.py` resamples an 81.92 km survey at 40 m source spacing onto
the 10 m game lattice. The 10 m heights before island shaping replace
the overlap, with a 500 m transition. This restores distant mountains,
reduces the largest skyline miss and leaves the six local measurements
unchanged. It requires a temporary 8192² height field, 128 MiB versus
32 MiB at 4096². The wider field has no additional cover or water assets.
The game ships the smaller region.

Measured on a Ryzen 7 7840HS and RTX 4060 Laptop GPU on Linux. Each trial
used 40 warmups and 320 submissions with a fence between frames. CPU
measurements surround selection and draw recording, GPU timestamps bracket
the terrain-only pass. Readback, initialization and all colour work are
excluded. These are isolated pass costs. Other CPU users were active.

| Density / extent | Patches | CPU median / p95 / p99 µs | GPU median / p95 / p99 µs |
| --- | ---: | ---: | ---: |
| 320 / island | 1374 | 43.73 / 60.23 / 74.90 | 146.14 / 148.22 / 167.78 |
| 320 / wide | 1704 | 56.65 / 104.63 / 160.21 | 212.26 / 219.97 / 244.86 |
| 168 / island | 486 | 18.77 / 31.07 / 73.71 | 56.51 / 58.08 / 71.55 |
| 168 / wide | 585 | 20.09 / 29.92 / 34.40 | 84.80 / 89.66 / 124.10 |

At density 168 the island skyline measured 7.09 / 19.93 / 34.62 px.
The native pose still captures the near ridge and both lakes closely.
Raising tessellation alone contributes little to the missing silhouettes.
Both offscreen probes ran cleanly under `tools/validate`.

## Survey data and integrity

The north DTM 10 prior has a half-cell shift in both axes. `terrain.cpp`
interpolates it to the southern grid and smooths across the 380 m overlap.
The maximum difference in that strip was 15 m. The existing geology
generator aligned four newer 10 m surveys, falling back on 9,453 inland
samples. It found 402 reference lakes spanning 96.83 km². The resulting
island has 1,187.48 km² above sea level. The highest point is 1,996.51 m
in game coordinates.

`cover.cpp` assembles 32VMP and 32VMQ Sentinel-2 L2A mosaics before
interpolating their 20 m B11 bands to 10 m centres. The overlap test on
the 80 m strip gave mean absolute differences of 20.6–35.2 reflectance
codes in July, 30.6 in June B11 and 93.5 in June B03, on a 10,000-unit
scale. All 11,889,760 evaluated land cells had data. The cover model
estimated 115.78 km² of canopy and 220.48 km² of snow before quantization.
The same shared cover generator rebuilt the previous fjord and Olden
surveys byte-for-byte in an isolated output directory. A second Tafjord
rebuild also matched both assets exactly.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `tafjord.efh` | 9,435,826 | `416f1f947112032c4df7b77e0d86e57ba8d858146845b11d6e019993e006b333` |
| `tafjord.veg` | 10,560,090 | `b10015e314f16c96b2c2ec1d02e3656e4d9438c531426d774394c549f657fa0c` |

## Illumination from terrain and coaming

**A reasonable illumination hypothesis is grid azimuth 252°, elevation
32°.** This remains uncertain. The visible scene contains reflections,
thin cloud, a changing snow line and substantial aerial perspective.
[Lalonde et al.](https://graphics.cs.cmu.edu/people/jlalonde/pubs/papers/lalonde_ijcv_11.pdf)
combine several illumination cues, and the
[NeuSky study](https://www.ecva.net/papers/eccv_2024/papers_ECCV/papers/07067.pdf)
explores scene visibility and sky constraints. This diagnostic instead
has a measured terrain model and one photograph. It estimates directional
consistency using that photograph and terrain without any rendered RGB
input. [Solar geometry](https://gml.noaa.gov/grad/solcalc/solareqns.PDF)
restricts candidates to an assumed warm-season declination range of
10°–23.45° at about 62.1° north, allowing approximately 1.25° for grid
convergence. The geographic declination implied by 252° / 32° is about
19.7°. This geometry cannot identify a unique date.

`solar.py` traces 505,982 bilinear profiles from 8,161 terrain receivers
using the same DDA. The first 4 m are omitted for self-intersection, and
the known elevation ceiling and minimum 18° solar altitude bound the rays.
A cosine term from the local terrain gradient and cast visibility predict
direct irradiance. A 4° azimuth and 2° elevation sweep compares that term
with brightness and log red/blue in the JPEG. Each comparison projects
out distance, packed cover channels and a separate incidence-normalized
estimate of July green reflectance. The exposed-rock sample rejects
bright white pixels, strong vegetation and substantial July snow. Each
region and each cue receive equal weight to prevent a large close patch
dominating the result.

| Region | Samples | Partial r at 220° / 47°, brightness and red/blue | At 252° / 32° |
| --- | ---: | ---: | ---: |
| Middle summit | 263 | .567 / .650 | .630 / .714 |
| Left slopes | 340 | .164 / .108 | .276 / .200 |
| Near crest | 1502 | .182 / −.242 | .098 / −.294 |
| Nearest shoulder | 1336 | .423 / .047 | .497 / .187 |

The optimum was 252° / 30° at .292 mean partial correlation. The
recommended 252° / 32° yields .288, versus .237 at the starting 220° / 47°.
Eight alternating spatial subsets using 16, 24, 32 and 48 px blocks choose
248°–260° and 30°–34°. Omitting one terrain group at a time gives
236°–256° and 30°–34°. The near crest contradicts the other groups.
Cast shadows alone have limited leverage. Removing the occlusion term at
252° / 32° reduces the left slope correlations to .263 / .182, leaves
the middle essentially unchanged and gives mixed changes nearby. The
evidence comes mainly from facet orientation. These diagnostics cannot
separate all residual albedo, canopy and meteorological effects.

The estimated sun vector in the glider frame is (−.893, .446, .063),
grazing from the left. The left and right halves of the visible coaming
have patch medians of 185 and 141 across JPEG channels. The corresponding
raised housing samples are 152 and 70. This supports left-side incidence.
The unknown housing geometry and reflectance give no precise elevation
constraint. Camera exposure was held separate throughout.

## Snow timing and coverage

Contains modified Copernicus Sentinel data 2018, 2020, 2021 and 2023.
The [data licence](https://ewds.climate.copernicus.eu/licences/ec-sentinel)
and [archive](https://registry.opendata.aws/sentinel-2-l2a-cogs/) apply to
the additional measurement dates. Only the two 2018 surveys in CREDIT.md
contribute to the distributed terrain. For each of the [geology study's
dates](../geology/README.md), `seasonal.py` obtains the corresponding
32VMP green, SWIR and scene-classification tiles intersecting this
mountain group. The metadata state that the bottom-of-atmosphere offset
was already applied in these files. See the [archive offset
discussion](https://github.com/Element84/earth-search/issues/71).
The cloud, cirrus and cloud-shadow labels covered none of the tested
sites. These labels do not rule out residual cloud or snow confusion.

The comparison uses [Gascoin et al.'s index
estimate](https://www.mdpi.com/2072-4292/12/18/2904) with the geology
pilot's green gate and >50% cutoff. The reference proxy requires every
JPEG channel above 187 and a channel span below 42. A manually measured
border excludes the cockpit, strong gauge reflection, yaw string and
sky. Sites farther than 9.5 km are excluded. The satellite bands are
sampled at actual terrain hits. The material row evaluates the original
snow blend at its 50% point in `landscape.glsl`, before illumination.
The white proxy can include sunlit rock and miss shaded snow.

| Fraction | Banked ridge A16 | Snow channels A17 | Mountain shadow A20 | Nibba shoulder | All 131,423 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Photo white proxy | .106 | .443 | .064 | .515 | .324 |
| Material | .149 | .933 | .531 | .835 | .574 |
| [2018-06-08](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2B_32VMP_20180608_1_L2A) | .151 | .932 | .533 | .831 | .576 |
| [2018-07-01](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2B_32VMP_20180701_1_L2A) | .076 | .864 | .462 | .790 | .504 |
| [2018-07-26](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2A_32VMP_20180726_1_L2A) | .017 | .411 | .128 | .493 | .279 |
| [2020-06-25](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2A_32VMP_20200625_1_L2A) | .305 | .975 | .657 | .896 | .713 |
| [2020-07-25](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2A_32VMP_20200725_1_L2A) | .155 | .954 | .517 | .864 | .613 |
| [2021-07-02](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2B_32VMP_20210702_1_L2A) | .095 | .805 | .434 | .803 | .505 |
| [2023-06-10](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2A_32VMP_20230610_0_L2A) | .604 | .997 | .915 | .964 | .852 |

A mature melt phase fits the foreground snow amount better, while a
wholesale switch to July 26 removes too much on A16. It also worsens
A17 intersection over union from .451 to .282 despite much closer
areal coverage. At x590 y850 in the 102 × 128 px close sample, median
slant distance is 515 m. A 10 m terrain interval spans about 12.3 pixels
horizontally and 9.7 vertically. Deposits that narrow need subcell
topography and melt physics. The data support seasonal coverage and
redistribution of snow into hollows, with substantial uncertainty about
the actual date and shape of individual deposits.

The separate `melt_test.py` uses the rounded five-coefficient estimator
from [geology/melt.py](../geology/melt.py) unchanged on a 10.24 km window
in Tafjord, outside its two training regions. The window uses the same
replicated 20 m samples and July 1 class exclusions as that check. This
tests transfer to an additional area. It does not evaluate later melt.

| July 1 comparison | June-only RMS / IoU | Pooled model RMS / IoU |
| --- | ---: | ---: |
| 454,953 clear June snow sites | .4092 / .5010 | .1832 / .7398 |
| 175,758 sites above 1,500 m | .2910 / .7319 | .1524 / .8603 |

## Reproducing the checks

Run from the project root using the normal game dependencies, Python 3.11+
with NumPy, SciPy, Pillow and tifffile, plus libtiff, zstd, unzip and curl.
The ordinary camera comparison can run directly with the distributed game
assets. It does not need the attachment or the offline survey caches.

```bash
make build/reference
build/reference tafjord tafjord.png
```

For a fresh survey reconstruction, prepare the caches as described in
[CREDIT.md](CREDIT.md). The optional probes build separately.

```bash
export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1
d=.cache/bankview
b=build-bankview
r=research/bankview
python3 "$r/fetch.py"
"$r/rebuild"
cmp assets/tafjord.efh "$d/assets/tafjord.efh"
cmp assets/tafjord.veg "$d/assets/tafjord.veg"
python3 "$r/fetch.py" --only coarse-map
python3 "$r/fetch.py" --only horizon
make -f Makefile -f "$r/lab.mk" BUILD="$b" "$b/ridge.so" "$b/bank-depth" "$b/bank-view"
python3 "$r/accuracy.py"
python3 "$r/align.py" --stress
python3 "$r/panel.py"
python3 "$r/horizon.py"
read -r -a eye <<< "$(python3 "$r/align.py" --arguments)"
"$b/bank-depth" assets/tafjord.efh "$d/current.depth" "${eye[@]}" 320 320
"$b/bank-depth" "$d/wide.r16" "$d/wide.depth" "${eye[@]}" 320 320
python3 "$r/verify.py" "$d/current.depth" "$d/wide.depth"
"$b/bank-view" assets/tafjord.efh "$d/trim.png" "${eye[@]}" 252 32 320 310.25 0 32.27
```

The two trailing arguments of `bank-depth` are density and trial count.
Change only the first to 168 to reproduce the lower-density measurements.
The following optional commands require the local attachment in its
original project location. The fetch step reads only public mapping sources.
The listed hashes apply to the decoded sample windows.

```bash
python3 "$r/chart.py"
python3 "$r/seasonal.py" --fetch > "$d/seasonal.sha256"
cmp "$r/seasonal.sha256" "$d/seasonal.sha256"
python3 "$r/melt_test.py"
python3 "$r/snow.py"
python3 "$r/solar.py"
```
