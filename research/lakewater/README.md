# Water study

All measurements and images use the actual Vulkan renderer and local
reference photographs. The game has no access to the photographs. Terrain
in the validation frames is adapted from [© Kartverket](https://www.kartverket.no/),
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
[Survey and transformation notes](../../assets/SOURCES.md).

[Fjord reflections, windrows and shallow water](fjords.md) compares
Geiranger flight sequences with photographs and a handheld pan.

## 1. Oldevatnet, water leaving the surface

I separated sky, reflected light, body light and air with half-float GPU
readbacks in an isolated copy of the renderer. At row 640 of the registered
Oldedalen frame, even a black lake under the existing air model gave display
RGB about (36, 51, 74). At that location, the photograph is close to
(2, 123, 129). Reducing a nonnegative red albedo to zero alone cannot
account for this difference.

[Silt measurements in a Norwegian lake](https://doi.org/10.1029/WR024i004p00561)
explain why the visible peak shifts toward green. The
[2026 western Norwegian fjord study](https://www.sciencedirect.com/science/article/pii/S0079661126000613)
shows how strongly the distribution varies by site. The
[GLAM BioLith-RT model](https://www.frontiersin.org/journals/earth-science/articles/10.3389/feart.2019.00267/full)
separates deep backscatter and bottom influence, while the
[2025 Kachemak Bay study](https://www.sciencedirect.com/science/article/pii/S2214581824004701)
found a 13% green reflectance peak in a glacial endmember at that site.
These measurements guide scale and spectral shape. There are no measured
local optical coefficients for this scene.

Using [Wyman et al.'s CIE fits](https://jcgt.org/published/0002/02/01/paper.pdf),
`python3 research/lakewater/reflectance.py` projects a broad positive lobe
centred on 510 nm to a signed linear sRGB triplet. A negative red primary
is possible for genuine cyan light outside the display gamut. Keeping
that sign until after reflection and air avoids discarding the chromatic
difference. [Spectral rendering comparisons](https://www.momentsingraphics.de/SpectralRendering3Results.html)
and [real-time spectral water research](https://doi.org/10.1111/cgf.15009)
motivate this inexpensive offline approximation. Scaling a single response
by RGB irradiance is an approximation under coloured light. The lobe and
its amplitude were selected against the photograph.

For a reproducible metric, render the native registered camera and its
diagnostic classification. Compare the same pixels as in the
[matched region measurements](../matching/README.md), excluding a margin
of dry land and uncertain shoreline.

```sh
make build/reference
build/reference olden .cache/old.png .cache/old-mask.png
python3 research/lakewater/measure.py olden .cache/old.png .cache/old-mask.png
python3 research/matching/texture.py 4 .cache/old.png
python3 research/matching/texture.py 5 .cache/old.png
```

On the initial 1280 × 786 renderer, just changing the deep-water spectrum
reduced the display RGB mean absolute error in 52,770 near-water samples
from 28.21 to 12.64 and central basin error from 27.24 to 6.68. The
first fit still had spurious sun glints and a faint far reflection. The
remaining comparisons below use the same camera. Each step is measured
before proceeding to the next issue. These figures describe an in-sample
appearance fit, with sky, land and display held fixed, rather than a
spectral validation.

## 2. Reflected ridge and solar glints

[Lagarde's Fresnel notes](https://seblagarde.wordpress.com/2013/04/29/memo-on-fresnel-equations/)
and [PBRT](https://pbr-book.org/3ed-2018/Reflection_Models/Specular_Reflection_and_Transmission)
describe the dielectric equations. With incidence cosine c and relative
index n = 4/3, form u = c / sqrt(n² − 1 + c²). The two amplitudes up to
sign are (1 − u)/(1 + u) and (1 − n²u)/(1 + n²u). Their mean square is
the reflectance. This needs one inverse square root and two ratios. For
10,001 evenly spaced cosines the old Schlick expression had peak absolute
error 0.05909 and RMS 0.02455. A direct rational approximation with a
cubic denominator reduced these errors to 0.0000372 and 0.0000149.
It did not consistently outperform the exact equations in 1920 × 1080
Vulkan tests on the RTX 4060 Laptop GPU. Median `land` pass time on a
frame of calm water was 0.2693 ms exact versus 0.2703 ms approximate.
A banked shoreline yielded 0.3359 versus 0.3400 ms and offshore at 500 m
0.2662 versus 0.2580 ms. I kept the simpler exact version. These are
per-pass timings over 320 moving wave frames after 120 warm-up frames,
with background load and GPU clocks uncontrolled.

[Bruneton et al.](https://evasion.inrialpes.fr/Membres/Fabrice.Neyret/images/fluids-nuages/waves/Jonathan/articlesCG/real-time-realistic-ocean-lighting-using-seamless-transitions-from-geometry-to-BRDF-10.pdf)
motivate transferring unresolved slope variance to the lighting footprint.
The large exposed-sea roughness was overwhelming the reflection at the
sheltered lake. Lowering its wave scale consistently in vertex displacement
and shading restored the pointed outline. A small angular floor covers
a finite solar disc. The masked near-field MAE fell to 8.72 and the
reflected ridge's luma standard deviation rose from 5.6 to 9.9 (photo
32.1). At this stage the glacier reflection still lacks sky radiance and
the near inlet needs shallower, more varied light. All comparison images
are engine outputs. The original photograph was only used to measure
the match.

## 3. Spectral water-column transport

The appearance fit in §1 fails to predict a new suspension, a different
bottom depth or another light spectrum. It served as a diagnostic. I
replaced it with a common forward model for all the regions. The model
starts from inherent optical properties in inverse metres, computes the
upwelling radiance, and projects the result into the renderer's working
primaries.

- [Pope and Fry](https://pubmed.ncbi.nlm.nih.gov/18264420/) measured
  pure-water absorption. I interpolated 10 nm samples of published optical
  constants from [Tables 3 and 4](https://seabass.gsfc.nasa.gov/archive/USM/lohrenz/documents/Cruise_report_Pelican_AprMay2006.pdf).
  Molecular backscatter falls rapidly towards red.
- [Alpine-lake measurements, Appendices 8.1.1 and 8.1.2](https://www.research-collection.ethz.ch/server/api/core/bitstreams/0eda8095-ec6d-47d2-9a57-b94f9b111f6b/content)
  give the order of magnitude and spectral shape of rock-flour
  absorption and backscatter. The kernel uses 0.026 and 0.0203 m²/g at
  440 and 550 nm respectively, with exponential and power-law falloffs.
  [Dissolved organic absorption](https://link.springer.com/article/10.1007/s10712-018-9476-0)
  contributes a separate exponential. The clay family assumes stronger
  [iron absorption](https://aslopubs.onlinelibrary.wiley.com/doi/10.4319/lo.2004.49.3.0756).
  The concentration ranges and analogue selection in `suspension()`
  are scenario assumptions. Seasonal, biological, particle size and
  catchment differences can exceed the numerical errors below.
- [Lee et al.](https://repository.library.noaa.gov/view/noaa/43211/noaa_43211_DS1.pdf)
  relate absorption and backscatter, bottom return, water-column depth
  and geometry. Using k = a + bᵦ and u = bᵦ/k, I approximate the deep
  subsurface reflectance per steradian by u(0.089 + 0.125u). Separate
  optical depths attenuate the substrate contribution and bring the
  water-column term up from zero. The [QAA interface approximation](https://ioccg.org/wp-content/uploads/2020/11/qaa_v6_202011.pdf)
  motivates the internal feedback denominator 1 − 1.7r. I split out
  the two interface transmissions and n⁻² radiance conversion. At normal
  incidence, the two Fresnel factors give 0.540 with n = 4/3. For the
  sky the cosine-weighted mean transmission is 0.933542.
- [Real-time spectral rendering](https://doi.org/10.1111/cgf.15009),
  [2025 spectral water research](https://papiro.unizar.es/ojs/index.php/jji3a/es/article/download/11962/9854)
  and [recent bidirectional studies](https://www.sciencedirect.com/science/article/abs/pii/S0022407326000129)
  provide context for the compromises. The subsurface radiance is
  diffuse apart from the two path lengths and interface terms. The model
  lacks polarization, a full directional volume solution and measured
  local water samples.

### Integration and packing

On startup, 77 wavelengths spanning 380–760 nm are projected with
[Wyman et al.](https://jcgt.org/published/0002/02/01/paper.pdf) under a
6500 K reference illuminant. A quadratic polynomial in wavelength times
that illuminant spans three broad light spectra. Solving the resulting
3 × 3 system once makes the filter exact in this subspace. This preserves
the chromatic effect of terrain shadow and late sun better than scaling
a white-light result by RGB component-wise. Narrow emission lines lie
outside that assumption.

The shader uses three bilinear samples. RGB contains the response to
white, red and blue light. Their alpha channels carry the first derivative
with respect to substrate albedo. A quadratic correction follows from
expanding the internal feedback term at zero depth and mean bed albedo
0.12. This packing reduced the initial four-page 64 KiB table to 48 KiB
and removes the extra shallow-water lookup. There are 64 depths spaced
uniformly in log₂(1 + 16h), with the last column representing infinite
depth. Each of four suspension families has eight loading levels with
geometric interpolation of the underlying concentrations at construction.
The shader scales depth by the Snell-refracted sun and view secants.
A single mean upwelling path coefficient 1.4 replaces a separate rescaling
per wavelength and per bottom/column term. No spectral integration, heap
allocation or table upload occurs per frame.

```sh
make build/wateroptics
build/wateroptics .cache/optics.fp16
OPENBLAS_NUM_THREADS=1 python3 research/lakewater/verify.py .cache/optics.fp16
```

The Python check uses 1 nm sampling over 360–830 nm. It independently
evaluates both path lengths per wavelength, the bottom albedo and all
continuous medium parameters for 16,384 random configurations and five
illuminants. The oracle shares optical assumptions with the shader. It
measures approximation error against this model. It cannot establish
whether these optical properties match a particular lake.

| Medium | Incident spectrum | RGB RMS | p99 absolute | Peak absolute | Component-wise RMS |
|---|---:|---:|---:|---:|---:|
| Mineral | 6500 K | .000481 | .001548 | .001970 | .000481 |
| Mineral | 2200 K | .000754 | .002764 | .004651 | .005843 |
| Mineral | Rayleigh sky | .000435 | .001309 | .002085 | .003215 |
| Marine | 2200 K | .000655 | .003040 | .005027 | .003318 |
| Humic | Rayleigh sky | .000273 | .001020 | .001848 | .000664 |
| Clay | 3200 K | .000111 | .000466 | .000952 | .000522 |

Absolute errors are in linear RGB with brightest incident channel
normalized to one. In the first implementation, piecewise linear
illuminant reconstruction gave mineral sky RMS 0.001109. A quadratic
basis reduced it to 0.000519. The shallow-water correction then reduced
it to 0.000435. The largest remaining numerical errors occur on bright
beds under extremely warm sun, since the albedo derivative still uses a
diagonal RGB filter.

The initial implementation spent most of the table build evaluating
an exponential twice per path. Restricting optical thickness to
[0, 40] limits the discarded transmittance to 4.25 × 10⁻¹⁸.
After a binary range reduction on [−ln(2)/2, ln(2)/2], a
[degree 3/3 Padé approximation](https://mathworld.wolfram.com/PadeApproximant.html)
uses a quadratic even part and a cubic odd part. All 24,576 half-float
entries compared numerically equal to the original standard-library
version. The only bit differences were signs of zero. Over 80 builds
per implementation on a pinned Ryzen 7 7840HS, median construction
time fell from 4.03 to 3.03 ms. The p95 times were 9.08 and 10.45 ms
respectively, so this run gives no evidence of improved tail latency.

A first deep-water test with the physical model raised the Olden near
MAE to 22.89 from the diagnostic fit's 8.72. The green and blue means
are close to the observed (132 and 144 versus 138 and 147), while red
remains much higher (67 versus 17). Vatn centre MAE was 7.41. These
observations isolate the disagreement before adding depth, changes in
incident radiance or display transforms. No parameters are selected by
camera, registration or screen location.

The deep-water test took 0.312/0.643 ms p50/p95 in the main shading pass
looking down on calm water at 42 m, 0.341/0.637 ms at a banked shoreline,
and 0.251/0.302 ms offshore at 500 m. The former constant-colour path
took 0.269/0.591, 0.336/0.716 and 0.266/0.642 ms in separate runs under
the same measurement protocol. The timings include all land and water
shading. Variations in background load exceed some differences.

## 4. Inferring optical depth at an unsurveyed shore

The height data used for flight provide a water surface on the high
lakes and constant negative heights in much of the sea-level survey.
For instance the Olden water samples are dominated by −0.5625 m.
Treating these values as measured depth makes almost all the water a
single shallow colour. [NVE's depth map metadata](https://gis3.nve.no/metadata/tema/Dybdekart.html)
limits use of those maps. This implementation uses only the existing
terrain survey and its lake mask.

[HydroLAKES](https://www.nature.com/articles/ncomms13603) evaluates
extrapolating land slopes underwater and notes the risk of overestimating
depth. The [2026 terrain-feature study](https://www.nature.com/articles/s41598-026-43121-7)
investigates the effect of slope sampling scales. A
[2026 reconstruction paper](https://agupubs.onlinelibrary.wiley.com/doi/10.1029/2025WR041924)
uses virtual lakes cut from exposed terrain. I used this last idea as a
validation exercise on the game's terrain. Recent
[land and sea fusion research](https://www.mdpi.com/2220-9964/15/12/522)
also motivates a signed field through the shore. In this application,
the field is only used to infer light transport and wave conditions.
The original terrain and lake mask continue to define the waterline.

### Angular distance estimate

A single GPU pass builds a 40 m field at load. Each work item tests
twelve bearings at increasing radii, bisects any crossing four times
and measures the gradient on the landward side over 25, 60 and 120 m.
For a straight coast at perpendicular distance D, a ray at angle a to
its normal has length d = D / cos(a). The measured directional slope
for a constant gradient g is g cos(a). Thus their product estimates
depth without a separate estimate of the shoreline normal. Weights of
d⁻⁸ favor the near coast and suppress rays at grazing angles. The
positive half of cos⁸ has angular mean 35/256. Twelve evenly spaced
directions in opposite pairs integrate that quantity exactly for an
untruncated straight boundary. Inverting the weighted moment gives a
continuous distance estimate. For curved coves and multiple shores
this is a local approximation. Near the outer search radius it blends
to an optically deep-water prior.

The atlas stores √(D + 64)/24, √slope, local wind fraction and the
square root of the fetch fraction in RGBA8. Signed distance spans
−64 to 512 m. Zero falls exactly on code 85. The map costs 4 MiB per
4096² region, 24 MiB for six regions. It reads the already resident
terrain and lake textures, writes the final texture directly and uses
no intermediate full-size image or CPU readback during play. Measured
startup for the initial 1,048,576-texel Olden compute pass on a laptop
RTX 4060 over 40 repetitions was 1.926/3.023 ms p50/p95. CPU spectral
table construction on this loaded machine took 9.32/14.78 ms once per
renderer in the same test. GPU clocks and CPU contention varied.

```sh
make build/waterfield build/waterfieldaudit
VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json FLY_GPU=llvmpipe \
  LP_NUM_THREADS=1 tools/validate timeout --kill-after=1s 5s build/waterfield --probe
tools/validate timeout --kill-after=1s 5s build/waterfield --probe
tools/validate build/waterfield
build/waterfieldaudit assets/olden.efh 0 40
build/waterfieldaudit assets/olden.efh 300
build/waterfieldaudit assets/fjord.efh 850
```

The tiny probe executes a single 8 × 8 workgroup over a 32 × 32 ramp
with its bed clipped away. Both llvmpipe and RTX validation produced
peak shoreline error 0.6594 m and peak relative depth error 2.34%.
The larger test covers 16 orientations and four gradients, the sea
and a high lake. Across 2,400 near-bank samples the absolute distance
error at field texel centres was 0.85/2.97 m p50/p95. The relative
depth error at 60–270 m from shore was 3.44/9.09% on 1,537 samples.

The second check hides the original terrain below a horizontal flood.
A representative bottom transmittance exp(−depth / 5 m) emphasizes
the area where the bed is visible. This proxy tests bathymetry
independently of the table and display. The original survey available
for cross-checks itself contains flattened lakes.

| Hidden terrain | Samples 0–50 m | MAE at 0–2 m | MAE at 2–5 m | MAE at 5–10 m | Transmittance MAE | Fixed slope 0.15 MAE |
|---|---:|---:|---:|---:|---:|---:|
| Olden, 300 m | 6,077 | 0.79 m | 2.37 m | 3.50 m | .0380 | .1360 |
| Fjord, 850 m | 8,542 | 0.79 m | 1.90 m | 2.65 m | .0479 | .2273 |

Steep slopes extrapolated under broad, flat basins can be very wrong.
At 20–50 m the Olden flood depth bias reached +47.34 m and Fjord
+5.32 m, where the model's bottom contribution is already weak.
These inferred values are unsuitable for navigation or claims about
surveyed depth. They are never used as terrain collision geometry.

### Oblique rays through the surface

[Recent Newton-based refraction work](https://jcgt.org/published/0015/01/03/paper-lowres.pdf)
formulates a ray hit by finding a zero of a surface function. Here the
bed is available in water coordinates, so a single additional field
lookup supplies an approximate directional derivative. For a refracted
ray with horizontal travel **v** per metre of descent, a bed function
h(**p**) and initial depth d = h(**p**), solve
s = h(**p** + s**v**). A secant using s = 0 and s = d gives
d² / (2d − h(**p** + d**v**)). This is exact on a plane, given an
unclipped height field. Limit the step to 4d for grazing rays and fade
this correction out between 48 and 96 m as the bed contribution
becomes negligible. The refracted slope spreads the bottom footprint
with depth and the RMS of unresolved surface normals.

```sh
build/waterfieldaudit assets/olden.efh 0 1 .cache/olden-field.bin
python3 research/lakewater/refraction.py .cache/olden-field.bin
```

In 8,192 randomized incident rays on the Olden field the oracle tests
256 steps then bisects the first sign change. It capped 18 rays at
four times the initial depth. T denotes exp(−depth / scale).

| Method | Depth p50 | Depth p95 | T at 5 m RMS | T at 20 m RMS |
|---|---:|---:|---:|---:|
| Vertical | 3.0319 m | 35.837 m | .02331 | .05119 |
| Shift once | .3345 m | 14.459 m | .02009 | .02961 |
| Bounded secant | .0569 m | 23.353 m | .00134 | .01227 |

The secant reduces both transmittance errors. Deep, nonlinear beds
still cause large depth errors, including a worse 95th percentile
than the simple shift. Shading the 42 m lake and a banked shoreline
took 0.376/0.690 and 0.420/0.809 ms p50/p95. These complete shading
timings include the texture read for the substrate and the depth
correction. The test used the same older renderer as §2.

## 5. Fetch, exposure and cold-water dissipation

The spatially uniform wave spectrum and the first sheltered-water scale
in §2 could not predict the difference between adjacent shores of a
single lake. The current model computes the energy available to each
FFT band at the sampled location. No basin label enters this estimate.

* The starting point is the [JONSWAP experiment](https://airsea.ucsd.edu/wp-content/uploads/sites/10/2019/10/Jonswap-Hasselmann1973.pdf)
  and its [fetch-limited parameterization](https://www.usna.edu/NAOE/_files/documents/Courses/EN455/EN455_Chapter3.pdf).
  The field in §4 integrates seven bearings across an 82.5° sector
  centred upwind, weighted with the squared cosine of angle. Each
  bearing runs to the next shore, up to 18 km. A fast search with
  geometrically spaced probes can miss narrow islands.
* The wind multiplier is the flight model's
  [terrain shelter proxy](https://gmd.copernicus.org/articles/16/5049/2023/#section2).
  Four upwind heights at 470, 780, 1280 and 1770 m sample the largest
  obstruction angle above the local 10 m reference. The prevailing
  open-water wind in this scenario is 4.8 m/s. A wind shift would
  require rebuilding this immutable field and the FFT source.
* [Lake Geneva observations](https://www.jlimnol.it/jlimnol/article/view/2048)
  show distinct rough and smooth patches around 1.5 m/s under the
  conditions studied. [Other lakes](https://www.mdpi.com/2073-4441/13/22/3270)
  have different wave climates. A single cutoff produced implausible
  edges. I model the competition between wind input and dissipation
  for each wavenumber instead. The closure approximates a steady breeze.
  It omits surface films, long-range swell transport and wave history.

For wavenumber k the dispersion is ω² = gk + 0.000074k³. The
[Plant wind growth rate](https://agupubs.onlinelibrary.wiley.com/doi/pdf/10.1029/JC087iC03p01961)
also appears in [recent wave momentum work](https://journals.ametsoc.org/view/journals/phoc/aop/JPO-D-25-0198.1/JPO-D-25-0198.1.xml).
I use β = 0.04 × 0.735 × (u₍*₎ k)² / ω with friction speed 0.0305U.
The factor 0.735 is the along-wind slope fraction of our FFT spectrum.
The model averages projected wind power before applying nonlinear
growth, an approximation to direction-dependent forcing.
[Kudryavtsev et al.](https://cdn.knmi.nl/system/data_center_publications/files/000/067/890/original/kmc_coupled_1999_part2.pdf)
describe competition with viscous loss 4νk². I choose ν = 1.5 × 10⁻⁶
m²/s for [cold water](https://iapws.org/public/documents/FPpx6/visc.pdf).
This assumes a common viscosity across maps and seasons.

Define f = max(0, 1 − 4νk²/β). A local quadratic energy sink would
reduce equilibrium power by the net growth fraction f. Approximate
relaxation toward equilibrium over one transit at group speed c𝗀 by a
backward Euler step, with dimensionless duration a = βF/c𝗀.
The damped response relative to the undamped one is then
f × [fa/(1 + fa)] / [a/(1 + a)] = f²(1 + a)/(1 + fa). This ratio
preserves the original fetch law as ν approaches zero. It is an
engineering closure, without a coupled nonlinear wave solver.
The [shallow-water height limit](https://pubs.usgs.gov/publication/70012260)
here assumes a significant height of at most 0.55 times depth.

### Keeping the calculation outside the per-pixel loop

The peak frequency in the gravity spectrum depends on U × F. At fixed
product the amplitude varies as U⁰·³³. One row of 64 lobe integrals
can therefore supply all 24 wind speeds after applying the damping
above. The startup code integrates 256 logarithmic wavenumbers, with
the same 4-way smooth partition as the FFT. Each band has two gains
computed from integrated power and slope power separately. A common
gain cannot preserve both moments when the peak moves within a band.
This approximation still uses the original FFT's wavelengths, phases
and temporal frequencies inside each band.

The additional 64 × 48 RGBA16F texels occupy 24 KiB appended to the
48 KiB optical table, with a single image and upload. Vertex
displacement looks up the height gains once. Shading looks up the
slope gains, including one lookup for local gust response. The
frequency response of a first-order relaxation β at angular rate Ω
is β / √(β² + Ω²). Representative wavenumbers of 0.9, 6, 26 and
125 rad/m approximate that response to a 150 m gust advected at
1.16 times the wind speed. The speed perturbation has about 7.3%
RMS. Its independent spatial phase and adjusted amplitudes capture
some [gust dependence](https://agupubs.onlinelibrary.wiley.com/doi/10.1029/2025GL116863).
The smallest band can still move in sheltered water. Its pressure
wrinkle scale follows [Perrard et al. Eq. 5.6](https://arxiv.org/pdf/1809.07387),
using the laboratory boundary layer thickness as a scale estimate.

```sh
make build/wavebalance
build/wavebalance
make -f Makefile -f research/lakewater/lab.mk build/waterstartup
build/waterstartup
```

In 800 speed and fetch combinations, a separate 2,048-point
quadrature with quadratic spacing compared each of the two moments
to bilinear interpolation of the half-float table and actual discrete
FFT band moments. Relative errors use the **undamped** reference as
denominator since the damped reference can vanish.

| Observable | RMS | Peak | Relative RMS | Relative peak |
|---|---:|---:|---:|---:|
| Significant height | .000110 m | .000660 m | .162% | 1.067% |
| RMS slope | .000159 | .001048 | .134% | 1.014% |

These are interpolation and quadrature errors. They cannot establish
optical roughness at a real site. For context,
[Cox and Munk's ocean observations](https://repository.library.noaa.gov/view/noaa/18847/noaa_18847_DS1.pdf)
predict mean square slope around 0.028 at 4.8 m/s. The undamped
simulation with an 18 km fetch gives 0.029. The conditional angular
spread of the FFT is narrower than in some of these observations.

On the pinned Ryzen 7 7840HS, 64 startup measurements after four
warmups gave the following p50/p95 times. The 1 MiB FFT seed took
5.030/6.110 ms, the 24 KiB wave gains 1.770/2.140 ms, and the 48 KiB
optical table 2.452/2.929 ms. The timing excludes Vulkan upload.

## 6. Directional solar reflection

The original isotropic distribution was inconsistent with the actual
wave gradients. It also broadened the reflected sun by a constant
amount in normal space. Near the horizon a round sun became a thin
vertical streak even over glassy water. Recent
[real-time work on discrete glints](https://arxiv.org/abs/2507.02674)
and [water-reflection filtering](https://link.springer.com/article/10.1007/s41095-021-0204-1)
show the sensitivity to the sampling model. Here the FFT already
provides a continuous gradient field and local unresolved power.
[LEADR](https://perso.liris.cnrs.fr/ostrom/publications/pdf/SAsia2013-LEADR_supplemental.pdf)
and [Heitz's masking analysis](https://jcgt.org/published/0003/02/03/paper.pdf)
motivate working with projected slopes and normalizing their visible
area.

The distribution now translates by the resolved slope in **horizontal
metres**. It uses twice the unresolved covariance, diag(1.47, 0.53)
times mean square slope in the wind basis. For a required half vector
**H** the conversion from density on the slope plane to density per
steradian and unit of resolved surface area multiplies by Nᶻ/Hᶻ⁴.
The Smith factors use the variance projected onto the viewing or
lighting direction. Texture lookup and the direct glint no longer
share a solar blur parameter.

### Keeping the source finite

For view and light directions **V**, **L**, let **s** = **V** + **L**,
**p** = **s**.xy / sᶻ and **t** = **L**.xy − Lᶻ**p**. A small change
d**L** shifts **p** by (d**L**.xy − dLᶻ**p**) / sᶻ. A luminous disc
of angular radius R has tangent-plane variance R²/4 on either axis.
Applying the derivative gives twice the covariance in slope space,
S = R²/(2sᶻ²) × (I + **p p**ᵀ − **t t**ᵀ). The pixel contributes
an additional angular variance approximated by a square's half-width
squared divided by three. To avoid a near-singular subtraction at the
horizon, use the identity
det(I + **p p**ᵀ − **t t**ᵀ) = (‖**s**‖²/(2sᶻ))².

The covariance alone gives a Gaussian sun. For a uniform disc, the
[Bessel series](https://dlmf.nist.gov/10.2#E2) for the normalized
Fourier transform 2 J₁(2√t)/(2√t) differs from its Gaussian factor
exp(−t/2) by 1 − t²/24 − t³/144 + O(t⁴). Transforming the fourth and
sixth derivatives back gives the short polynomial in
`waterglint.glsl`. It only runs where the source is appreciable
relative to unresolved waves. In the first trial the cubic produced
a second bright rim in HDR even though its integrated error was
small. The tangent at the inflection gives a decreasing continuation
of the tail. For extremely smooth water, projecting the wave spread
onto the normal and tangent of the actual solar limb gives a better
edge. The tangent variance shifts the edge inward by variance / (2R).
The transition between these regimes is approximate.

```sh
make -f Makefile -f research/lakewater/lab.mk build/waterglint
build/waterglint
```

The separate CPU quadrature samples Gaussian slopes for a nearly
smooth surface and integrates light directions over the sun for
rougher surfaces. Each row accumulates relative absolute radiance
error over a 79² area around the reflected sun at 5°, 15°, 45° and
75° elevations, with wind angles 0°, 45° and 90°. The final column
is signed relative integrated flux error in the same windows.

| RMS slope | Isotropic L1 | Directional L1 | Projected covariance L1 | Finite disc L1 | Flux |
|---|---:|---:|---:|---:|---:|
| 0 | 127.79% | 127.79% | 49.38% | .001% | −.001% |
| .0005 | 137.81% | 137.81% | 41.70% | 2.43% | +.015% |
| .001 | 135.76% | 135.86% | 31.61% | 7.36% | +.208% |
| .002 | 126.56% | 126.85% | 22.57% | 7.29% | +.342% |
| .01 | 63.72% | 61.57% | 9.76% | 2.10% | +.085% |
| .05 | 29.76% | 5.24% | .52% | .42% | +.128% |
| .15 | 29.77% | .36% | .20% | .20% | −.029% |

These are local estimates against the same single-scattering wave
assumptions on a flat mean surface. The oracle excludes camera
filtering and atmospheric attenuation. It does not cover the
planetary limb, where only part of the solar disc may be visible.
Limited support at zero roughness explains the large truncated-window
flux error for an isotropic Gaussian. The earlier camera-matched
Olden render with isotropic glints showed a broad white patch, with
mean absolute error 36.60 on the near lake. Directional slopes reduced
that to 24.22 under the same exposure and sky. The far ridge still
lacked contrast. A separate 7 m flight toward the sun confirmed the
thin streak changed into a small round reflection.

### Cost in the renderer

These are GPU timestamps from the RTX 4060 Laptop at 1920 × 1080. The
first comparison held the renderer, lens, wave field and atmosphere
fixed for 320 frames after a 120-frame warm-up. It measures the entire
land and water shading dispatch. The first finite-disc version lacked
the later monotone correction at the edge of the disc.

| Scene | Isotropic glint p50/p95 ms | Directional p50/p95 ms | Directional finite disc p50/p95 ms |
|---|---:|---:|---:|
| Olden | .378/.720 | .398/.722 | .370/1.557 |
| Calm | .416/.692 | .421/.677 | .396/.611 |
| Shore | .457/1.652 | .453/1.629 | .475/1.461 |
| Low ocean | .358/1.315 | .362/1.415 | .387/.625 |
| High ocean | .359/.562 | .371/.571 | .379/.620 |

Surface shading changes by tens of microseconds at the median. Tails
vary more than this effect. There are no additional frame-sized images,
dispatches or descriptor updates for these glints. Spatial wave gains
cost 24 KiB of static half-float data and one lookup for height, two
for shading including the instantaneous wind response.

In the newer shared renderer with the corrected tail, profile each path
separately. The following run used 240 measured frames per pose and
120 warm-up frames. CPU spans command recording and submission, with
the queue wait excluded. The shore pass, aircraft and optics can have
their own costs. GPU columns show p50/p95/p99 in milliseconds. There
is no active aircraft in these measurements.

```sh
make -f Makefile -f research/lakewater/lab.mk build/watercost build/waterpatch
tools/validate build/waterpatch
build/watercost 240
```

| Scene | CPU p50/p95/p99 | Waves | Mirror | Land + water | Full GPU |
|---|---:|---:|---:|---:|---:|
| Olden | .061/.129/.388 | .026/.031/.031 | .103/.122/1.172 | .481/1.426/1.718 | .998/2.143/2.372 |
| Calm | .044/.075/.107 | .071/.073/.074 | .075/.078/.087 | .436/.438/1.630 | .875/1.351/2.076 |
| Shore | .086/.163/.227 | .070/.072/.201 | .133/.138/1.350 | .572/.589/1.535 | 1.152/2.121/2.361 |
| 155 m/s | .065/.092/.142 | .067/.069/.070 | .114/.120/.125 | .465/.473/.474 | 1.016/1.041/2.196 |
| Low ocean | .025/.051/.142 | .060/.061/.062 | .056/.057/.058 | .425/.433/.433 | .781/.792/1.748 |
| High ocean | .028/.076/.156 | .026/.027/.027 | .054/.056/.056 | .415/.431/1.381 | .728/1.314/1.940 |

At this point the Olden near-water reference and simulation averaged
RGB 17/138/147 and 64/146/165. The far reflection gave 110/173/189 and
97/162/192. The far reflection's luma standard deviation was 28.3 in
the photograph and 12.4 in the render. Vatn basin gave 31/93/141 and
18/45/71 under heavy cloud. These are measurements of the whole optical
path. For example, the independent Vatn lighting control in the colour
audit showed median CIEDE2000 near 13.6 under this cloud and 2.9 in the
clear control with the same bulk absorption and scattering.

## 7. Preserving visibility at the mirrored waterline

The Skye sea showed dark upright marks below the horizon. A readback of
the 640 × 360 camera with a 320 × 184 reflection identified the failure.
Pixel (266, 131) saw water at about 10.75 km. The actual reflected depth
buffer contained sky at the centre sample. The later colour pass had
copied a 7.04 km bank into that sample, from a different direction. The
apparent object then sat in front of the water. Its distance erased
the projected wave blur, producing a dark, stationary strip.

[Glossy probe reprojection](https://d1qx31qr3h6wln.cloudfront.net/publications/siga20_glossyProbeReprojection.pdf)
and [recent hybrid reflection work](https://open.metu.edu.tr/handle/11511/119719)
deal with visibility and depth errors in projected reflections.
[Image-space intersection refinement](https://jcgt.org/published/0015/01/03/paper-lowres.pdf)
is also relevant when only an image of the target geometry is available.
Here the engine already has terrain elevations and a second camera.
An analytic visibility test in that camera can avoid another ray march.

Let H be the real eye height above the selected lake level. In the
eye-tangent coordinates of `grid.glsl`, the mirror origin sits H metres
below a sphere of radius R. A unit mirror ray **q** first reaches that
sphere at distance

* X = (R − H) qᶻ
* G = H(2R − H)
* d = √(X² + G) − X, evaluated as G / (√(X² + G) + X) when X > 0.

At that crossing a survey height above the level identifies dry land.
Only these dry receivers need extension across the clipped edge. A wet
receiver keeps its own ray. At dry receivers two neighbouring samples
toward increasing elevation can supply the missing bank. The candidate
must be nearer than the original hit and closer to d. For radial
distances A > B this second test is d ≤ (A + B) / 2. Multiplying through
by the positive inverse depths avoids both divisions and includes the
sky limit. The copied radiance records a depth of at least d.

Removing the old extension entirely produced bright leaks at banked and
low eye positions. Allowing a replacement only for empty sky texels
missed far hills visible through the same gap. The geometric test also
handles that case. Its remaining limits include the 10 m terrain
sampling, half-resolution silhouettes, the chosen two-texel support and
the approximation of a rough lake by a single mirror plane.

### Measurements

This table uses the mirrored HDR readback before exposure or temporal
filtering. For each non-sky distance D at its own ray **q**, evaluate
the altitude relative to the selected level as D qᶻ − H + drop(D **q**.xy).
Count a failure below −(.5 + |D qᶻ| / 1024) m to tolerate half-float
rounding and mesh curvature. The two right columns count water pixels
whose largest absolute RGB change exceeded .005 linear radiance against
the previous pass. These counts measure the extent of the change, not
ground-truth image error.

| Scene | Mirror samples | Submerged before | Submerged after | Simple deletion | Guarded fill |
|---|---:|---:|---:|---:|---:|
| Skye | 58,880 | 84 | 0 | 15 | 15 |
| Olden eye 7 m | 58,880 | 1,115 | 0 | 348 | 26 |
| Olden bank 29° | 58,880 | 1,002 | 0 | 356 | 5 |
| Olden registered | 256,000 | 185 | 0 | 0 | 0 |
| Vatn registered | 230,400 | 1,871 | 0 | 49 | 0 |

The largest low-view linear change fell from .222 for deletion to .011
for guarded filling. Skye no longer showed the pillars. The local
32 × 32 synthetic scene in `waterpatch` gives the mirror pass a
rectangular wall above a continuously wet field. On both llvmpipe and
the RTX, the previous fill copied wall colour into 36 of the other
texels. The new pass preserved sky in all of them.

At 1920 × 1080, the private renderer alternated 400 dispatches of each
reflection shader in ABBA order, reversing order on alternate command
buffers. The input depth and remaining bindings were held constant
after a single render at each position. This isolates mirror shading
and its mip chain, with warm caches. The p95 and p99 were affected by
large scheduling delays on the shared machine. Full-frame costs are
measured separately.

| Scene | Previous p50/p95/p99 ms | Guarded p50/p95/p99 ms | Median change µs |
|---|---:|---:|---:|
| Registered | .0604/.1910/1.4562 | .0632/.4564/1.4704 | +2.75 |
| Calm | .0605/.1413/1.5974 | .0584/.7096/1.5421 | −2.14 |
| Bank | .0932/.1337/1.2825 | .0930/1.1943/1.5211 | −.22 |
| Low | .0751/.0850/1.4866 | .0740/.1116/1.4869 | −1.12 |
| Ocean | .0525/.0554/1.4581 | .0495/.0524/1.4613 | −3.01 |

The pass still uses the same four RGBA16F mip levels. It trades up to
three unconditional neighbouring depth reads near and above the horizon
for one bilinear height query at a reachable crossing and at most two
depth reads on dry receivers. It adds no per-frame CPU work, image copy
or allocation.

## 8. Choosing a reflection plane at high magnification

The renderer can shade a mirrored view of one water level. In a 1° horizontal
view over Oldedalen, a small lake outside the image could take ownership from
the sea-level glacial lake. In one low pass the selected level stayed at zero
but its contribution fell to 3.4%. A different camera directed at the glacier
picked a lake at 273.88 m. No increase in pixel density can recover a missing
mountain reflection in either case.

The earlier [selection study](../statecheck/README.md) measured the cosine of
the angle to each lake. Its sea priority was proportional to the squared
viewport height in focal lengths. Both the priority and the largest
rejectable distance became poorly conditioned under high magnification.
I used the [positive vertex test](https://www.cse.chalmers.se/~uffe/vfc.pdf)
to bound each lake relative to the four side planes of the actual camera,
including roll and aspect. For a normalized inward normal `n`, the maximum
signed distance across the horizontal bounds is
`dot(n, centre-eye) + dot(abs(n.xy), halfExtent)`.
Computing the largest distance outside these planes gives a nonnegative
gap. Clipping a rectangle exactly gave strong single-frame coverage in an
initial experiment but 714 changes over 25% in a set of moving pairs.

The [implementation](../../engine/lakes.cpp) therefore uses a continuous
weight `(1 + (gap / (w × distance))²)⁻²`. It also adds `w²` to both
squared viewport spans during selection. This keeps the angular tolerance
equal in both directions. The actual projection remains unchanged. Among
trial widths 1/16, 1/8, 1/4 and 1/2, a quarter focal length retained good
coverage and eliminated abrupt changes in the normal motion test. The area
and centre distance bounds reject most candidates before testing the four
planes. The method is independent of frame time and previous poses.

The [independent ray test](../../tests/statecheck-water.cpp) traverses the
terrain on a 13 × 9 grid in each view. A water-majority view counts as missed
when the selected plane supports less than half the water hits by weight
within 0.75 m of their level. The measurements below compare adjacent
versions of the production function with the same plateau classification.
The `prior` column printed by the tool itself denotes an older historical
implementation. Use `live` for current results.

| Vertical field of view | Water-majority views | Missed before → after | Weighted support before → after | Moving pairs | Changes over 25% |
|---|---:|---:|---:|---:|---:|
| 0.3–18°, log uniform | 3,729 | 391 → 136 | 88.92% → 95.83% | 154,198 | 3 → 0 |
| 30–104° | 2,829 | 49 → 41 | 95.30% → 95.60% | 153,463 | 0 → 0 |

Motion advances at 156 m/s and 0.62 rad/s in 1/120 s intervals. The worst
contribution change over those narrow pairs was 0.173. A separate stress
test with full roll and greater height range produced five changes over
0.25 among 154,358 pairs, all at the same chosen level, and a peak of
0.444. Narrow stress support at aspect 9∶16, 16∶9 and 3.2 was 94.10%,
93.94% and 93.92% respectively. The selector still approximates lake
shapes by bounding boxes and lacks ridge occlusion. Other levels retain
sky lighting. Exact first-hit support in each pixel would require more
than one reflected view.

On the Ryzen 7 7840HS, pinned to CPU 14, the six-tile proxy included 346
bodies, 19,376 bytes of metadata and 17,280 recorded calls per version.
The new four normals occupy 96 bytes of temporary CPU data. There is no
new GPU resource, transfer or allocation.

| Workload | Prior p50/p95/p99/p99.9 ns | Current p50/p95/p99/p99.9 ns |
|---|---:|---:|
| Narrow | 1,773 / 3,727 / 4,077 / 7,865 | 711 / 1,663 / 1,933 / 2,324 |
| Standard held out | 541 / 902 / 1,132 / 1,453 | 571 / 992 / 1,242 / 1,643 |

```sh
make -f Makefile -f research/lakewater/lab.mk build/waterplane
maps=(assets/{olden,fjord,skye}.efh)
build/waterplane --holdout --narrow "${maps[@]}"
build/waterplane --holdout "${maps[@]}"
build/waterplane --extreme --narrow "${maps[@]}"
taskset -c 14 build/waterplane --bench --narrow "${maps[@]}"
taskset -c 14 build/waterplane --bench --holdout "${maps[@]}"
```
