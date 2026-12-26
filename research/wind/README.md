# Wind and terrain contact

Research and implementation notes · 26 December 2026

Terrain tests use synthetic fixtures and game regions. Norwegian DTM 10
terrain is adapted from [© Kartverket](https://www.kartverket.no/),
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
Skye uses NASA JPL [NASADEM HGT V001](https://doi.org/10.5067/MEaSUREs/NASADEM/NASADEM_HGT.001).
See [asset credits and modifications](../../assets/SOURCES.md) and
[regional sources](../regions/README.md).

## 1. Which airspeed belongs at the water surface?

The simulated sea already has a 10 m driving wind. The same
[water::Breeze](../../engine/spectrum.hpp) gives the aircraft its prevailing
direction and a neutral reference speed. At 4.8 m/s the low wind smooth-flow
term matters. Inserting a friction speed near 0.146 m/s in the smooth plus
Charnock relation with the corrected slope of 0.0017 gives a roughness on
the order of 0.02 mm. See [Edson et al. 2013 with 2014 corrigendum](https://airsea.ucsd.edu/wp-content/uploads/sites/10/2020/03/Edson-et-al.-2013-On-the-Exchange-of-Momentum-over-the-Open-Ocean.pdf),
[Met Office surface exchange, equation 373](https://metoffice.github.io/lfric_apps/science_guide/turbulence_schemes/bl_scheme_doc.html)
and the [2026 COARE update](https://agupubs.onlinelibrary.wiley.com/doi/10.1029/2025JC023539).
Use that fixed roughness for this moderate sea state. Re-solving fluxes at
every flight tick would require meteorological inputs the game lacks.

[ECMWF's surface wind guidance](https://confluence.ecmwf.int/spaces/FUG/pages/673551686/Section%2B9.3%2BSurface%2Bwind)
explains profile blending and exposure. [EPA AERSURFACE §2.4.1](https://nepis.epa.gov/Exe/ZyPURL.cgi?Dockey=P101DBVE.TXT)
motivates geometric roughness averaging over the upwind footprint. The game
uses four short upwind probes and the local ground height. Raised terrain
smoothly selects 0.18 m roughness, an artistic approximation for broken and
partly wooded land. The neutral logarithmic profile joins an authored flow
aloft at 760 m AGL, avoiding indefinitely growing wind. Land and sea curves
have matching values and slopes at their join. The profile assumes neutral
stability and fixed prevailing direction for the local weather scene.

[Profile test](../../tests/wind.cpp) over a flat plateau and open ocean with
the varying effects disabled gave 3.287 and 4.800 m/s respectively at 10 m
above each surface. Both rose monotonically to 7.200 m/s. Mean-only timings
for 120,000 calls on CPU 14 were 32 ns offshore, 80 ns over low relief and
55 ns aloft. This first experiment is the baseline for the complete field.

## 2. How much does upwind relief matter?

[HICAR §2.1, including 3D Sx](https://gmd.copernicus.org/articles/16/5049/2023/)
locates lee shelter using the maximum upwind slope observed from each
point in the air column. This is cheaper than solving flow at every cell.
[The 2026 comparison across atmospheric model data sets](https://wes.copernicus.org/articles/11/4407/2026/index.html)
describes the importance of actual terrain elevation and directional exposure.

Use the positive maximum of `(ground_upwind − aircraft_z) / (distance + 45 m)`
along the prevailing direction. The denominator suppresses sensitivity to
tiny close obstructions. Smoothly reduce the mean by up to 68% as this
number goes from 0.03 to 0.61. This is an authored response for a playable
mountain scene. The full HICAR solver additionally has atmospheric stability,
a terrain-position screen and a subsequent mass-consistency solve.

Instead of fixed logarithmic spacing I [selected probes offline](shelter.cpp)
against a dense scan every 10 m up to 1.8 km. I fixed six distances for
the local flow model, then greedily added and exchanged probes to minimize
`e²(0.01 + e²)` on half of a 36,680-point grid in the first region. This
penalizes occasional large errors on narrow ridges. At sea the test height
is 10 m. Over land it varies from 11 to 211 m above the DTM. These are
errors against the dense *same model* at a reference 4.8 m/s. They estimate
the quadrature error independently of any meteorological accuracy.

| Probes | Fjord held-out RMS | Olden held-out RMS | Worst in either |
|---|---:|---:|---:|
| 6 hand-picked | 0.2524 | 0.2341 | 3.0664 m/s |
| 13 hand-picked | 0.0873 | 0.0563 | 1.3745 m/s |
| 16 selected | 0.0572 | 0.0373 | 0.8221 m/s |
| **20 selected** | **0.0388** | **0.0244** | **0.6976 m/s** |
| 24 selected | 0.0266 | 0.0176 | 0.6547 m/s |

Twenty probes retain the local measurements needed later, sample 9× fewer
locations than the reference and keep RMS below 0.04 m/s in both regions.
The profile and shelter together cost 241 ns in the terrain-following test.
A 180 m synthetic ridge reduced the 10 m wind from 4.800 m/s in front of it
to 1.612 m/s at 270 m behind, recovering to 4.784 m/s at 1.7 km in this
isolated shelter experiment.

For optional ripple shading I also optimized a sea-only variant. Four
upwind samples at 470, 780, 1280 and 1770 m gave 0.0938/0.0689 m/s RMS on
Fjord/Olden sea points, improving on 0.4216/0.3851 with the initial six.
Run `make BUILD=build-wind build-wind/wind-shelter` and
`build-wind/wind-shelter` or `build-wind/wind-shelter --sea` to reproduce.

## 3. What bends the wind over a ridge?

[The LES-informed 2024 terrain updraft model](https://link.springer.com/article/10.1186/s40462-024-00457-x)
shows why the raw slope right under the aircraft cannot give a reliable
updraft, especially with a fine DEM. The 2026 [WRF and paragliding study](https://link.springer.com/article/10.1007/s00703-026-01215-x)
also highlights that observed climbs mix slope lift, rotors and convection.

I started with [the linear kinematic boundary condition](https://journals.ametsoc.org/view/journals/atsc/78/6/JAS-D-20-0370.1.xml)
and [the evanescent response in a neutral layer](https://journals.ametsoc.org/view/journals/atsc/60/16/1520-0469_2003_060_1981_amsasa_2.0.co_2.xml).
Take a small sinusoidal ground deformation of amplitude A, wavenumber
k and unit normal n. Choose x downwind. With the linearized ground
condition w = U ∂η/∂x and Laplace's equation for the velocity potential,
each mode decays as exp(−kh) with height. In units of UAk, the vertical
velocity amplitude is nₓ exp(−kh). The horizontal perturbation is in
quadrature and has vector amplitude n nₓ exp(−kh). Purely crosswind
terrain variations leave the ideal flow unchanged.

**Application.** Instead of a 3D grid or a terrain FFT, sample eight
wind-aligned squares of half-width r. Use centered first differences for
the slopes, pure second differences for acceleration and mixed differences
for flow around the hill. Evaluate both along the centreline and on the
two lines offset by ±r where appropriate. This gives exact cancellation
on a ridge parallel to the flow. Let t = (h + 12 m)/r and g = 1/(1+t²).
Each first-difference coefficient combines g² and t g². Each second-
difference coefficient combines g and g². The pole-free bases cheaply
approximate the response as height changes. The 12 m offset suppresses
unresolved roughness and spans just over one native DEM cell.

[Offline NumPy script](transfer.py) fits the coefficients to the analytic
response for wavelengths of 90–9600 m across 13 bearings and 20 heights.
No photos or specific terrain enter this fit. On 23 separate bearings,
53 new wavelengths and 14 new heights, RMS amplitude error in units of UAk
was as follows.

| Squares | Longest radius | Vertical | Downwind | Lateral |
|---|---:|---:|---:|---:|
| 6 | 2000 m | 0.01409 | 0.05813 | 0.03197 |
| 7 | 1610 m | 0.01203 | 0.06847 | 0.03312 |
| **8** | **3200 m** | **0.01077** | **0.04469** | **0.02813** |

This uses 64 terrain lookups, seven reused from shelter. No additional
terrain array is built. For steep terrain the perturbation smoothly
saturates at 42% of the mean speed. Rotate that vector onto the filtered
slope, conserving its magnitude and avoiding unchecked vertical
acceleration at cliffs. The correction fades 1600–2400 m above the
terrain. These are engineering limits for the game. Linear theory does
not predict breaking waves or separated flow. The resulting bounded
local field does not enforce global mass conservation.

[End-to-end C++ test](../../tests/wind.cpp) over 216 combinations of
quantized terrain, height, phase and wind bearing gave normalized
perturbation-vector RMS 0.0291 and peak 0.1131. The computed terrain
effect vanished on a parallel ridge to within 1e−10 in the same units.
The low-altitude run including exposure measured 0.87–1.02 μs per query.
The synthetic ridge now slows the approach to 3.883 m/s and its lee to
1.304 m/s, including the pressure effect of the mountain.

## 4. Does fine relief create an artificial high-frequency kick?

Atmospheric models use terrain filtering because a coordinate that follows
every small height variation can carry grid-scale signals far aloft. See
[the 2026 CliMA core](https://agupubs.onlinelibrary.wiley.com/doi/10.1029/2025MS005014),
[local vertical-coordinate smoothing](https://agupubs.onlinelibrary.wiley.com/doi/10.1029/2020MS002437)
and [the Alpine steep-slope evaluation](https://rmets.onlinelibrary.wiley.com/doi/10.1002/qj.4835).

I compared the preceding model with cubic B-spline reconstruction of
all distant terrain probes, a smoothed height coordinate in the potential
flow kernel and both together. The height variant used the mean of four
30 m axial neighbors. If Δ is the local terrain height minus that mean,
it adds Δh²/(h² + Δ² + 100) to h, always less than half of h in magnitude.

The [probe](gradients.cpp) moves 0.52 m horizontally at 240 Hz along the
wind at 36,456 positions per altitude per map. It deliberately includes
points next to cliffs where a whole airframe would already intersect them.
The table gives p99.9 of absolute change in vertical wind per tick divided
by tick duration. This describes the sampled *air*, in m/s². Aircraft
acceleration is different and depends on its aerodynamics.

| Reconstruction | 5 m AGL, Fjord | 50 m AGL, Fjord | Low flight cost |
|---|---:|---:|---:|
| Native bilinear | 45.72 | 5.19 | 0.87 μs |
| Cubic B-spline | 45.49 | 5.20 | 2.43 μs |
| Height smoothing | 44.97 | 4.89 | 0.89 μs |
| Both | 44.95 | 4.82 | 2.45 μs |

The worst change at 50 m actually increased from 11.6 to 18.8 m/s² with
height smoothing. Spline reconstruction reads 16 elevation codes per
position in place of four and retains nearly all the low-altitude shear
associated with rapid changes in terrain clearance. The native bilinear
model remains the choice. At 50 m the 99.9th percentile vertical change
over one 240 Hz tick was 0.022 m/s at Fjord and 0.018 m/s at Olden.
Build and run `build-wind/wind-gradients` to reproduce the selected
variant. An argument enables the varying parts of the field as well.

## 5. What should a moving pilot encounter?

[NASA's Dryden verification](https://ntrs.nasa.gov/search.jsp?R=20190000875)
documents time-filtered gusts and gradients. This game needs the same
wind at the same place and time under a different frame rate, camera,
aircraft heading or query order. The [2026 turbulent inflow review](https://www.sciencedirect.com/science/article/pii/S0167610526002539),
[2026 synthetic inflow method](https://www.sciencedirect.com/science/article/pii/S0021999125008757)
and [2026 assessment of random Fourier bounds](https://www.sciencedirect.com/science/article/pii/S0045793026001611)
motivate explicit control over total variance, spatial correlation and
continuity. [Guo et al.](https://orbit.dtu.dk/files/278575461/1_s2.0_S0960148122007844_main.pdf)
describe the spectral tensor and advection problem. [The 2026 random
sweeping study](https://journals.aps.org/prxenergy/abstract/10.1103/dsz3-zftt)
also considers loss of coherence over time.

The [mode generator](../../engine/wind.modes.hpp) uses an isotropic von
Kármán spectral shape at a 65 m length scale with an aircraft-scale rolloff.
In log wavenumber space integrate q⁵(1 + q²)^(−17/6) exp(−7 k²) for
q = 65 k from 1600 m to 14 m wavelength. Those limits and the smoothing
scale are game choices. Three perpendicular wave vectors receive equal
power at each of 24 energy quantiles. Both transverse polarizations of
each wave are evaluated in quadrature, alternating handedness. The
circular polarizations reduce sensitivity to picking just one random
transverse direction. A fixed per-mode advection speed plus a spread
of sweeping velocities prevents an artificial single frozen pattern.
Mode phases never depend on local height above terrain multiplied by
total elapsed time, which would drive spatial shear without limit.

[Field data compiled in Table 2](https://agupubs.onlinelibrary.wiley.com/doi/full/10.1002/2017JD027041)
and [recent surface-layer measurements](https://journals.ametsoc.org/view/journals/mwre/151/1/MWR-D-22-0071.1.xml)
give the scale of neutral-layer standard deviations. Choose along, lateral
and vertical targets of 2.39, 1.92 and 1.25 in friction velocity units,
with shear covariance −1. A fixed lower triangular transform M on
polarizations gives these second moments. Apply M⁻ᵀ to the wave vectors
so every mode still satisfies k·a = 0. This property applies to the
homogeneous kernel. Multiplication by the local intensity profile and
the addition of terrain effects can introduce divergence.

**Spatial validation.** For a separation r, integrate the continuous
three-dimensional isotropic spectral tensor. Its longitudinal correlation
per shell is 3(sin x − x cos x)/x³ for x = k r, and the transverse
correlation is 1.5 sin x/x minus half that longitudinal term.
[Offline angular quadrature](temper.cpp) minimizes the squared Frobenius
error of the symmetric two-point covariance over 17 distances and
64 directions. It rechecks on separate distances and directions.
Only the resulting radii and orientation seeds ship in the runtime.
The values below compare RMS error over the nine tensor elements.

| Representation | Waves | Held-out symmetric covariance RMS |
|---|---:|---:|
| Linear, equal-energy shells, pseudorandom orientation | 72 | 0.05877 |
| Linear, optimized orientation | 72 | 0.05072 |
| Linear, optimized orientation | 144 | 0.03336 |
| Circular, optimized orientation | 72 | 0.03294 |
| Circular, optimized orientation | 96 | 0.02794 |

[Phase approximation](pulse.py) specializes range reduction for cycles
already available in double precision, following the small-interval
polynomial approach used in [LLVM libc](https://lists.llvm.org/pipermail/libc-commits/2025-March/043764.html).
One reduction gives both sine and cosine. The folded polynomial reaches
±1 exactly and has zero derivative at the fold. Use default IEEE rounding
to nearest. The mode test bounds each fundamental frequency at 300 m/s
through a 15 m/s breeze, requiring at least four samples per period at
240 Hz. This check covers the gust kernel before spatial envelopes.

Across 32,768 positions up to 1000 km per horizontal axis and random
times up to 75,000 s the final RMS ratios were 2.385, 1.935 and 1.248.
Shear covariance was −0.982. The mode table occupies 6336 bytes and is
shared. Maximum |k·a| was 8.67×10⁻¹⁹ in cycles/m units. Peak sine or
cosine error was 3.16×10⁻¹¹ over 65,537 phase samples. The [independent
two-point test](coherence.cpp) measures actual samples on the 10 m sea
plane. It compared 16,384 pairs per separation for 10 distances and four
bearings against the analytic anisotropic correlation integral.

| Separation | Original linear / log-spaced | Final circular / energy quantiles |
|---|---:|---:|
| 13 m | 0.023 | 0.016 |
| 52 m | 0.078 | 0.039 |
| 100 m | 0.151 | 0.034 |
| 200 m | 0.177 | 0.063 |
| All distances, 1–800 m | 0.0959 | 0.0422 |

These RMS errors use normalized component covariances. Long separations
can retain spurious correlations because a finite sum of plane waves
cannot reproduce a continuous spectrum exactly. Alternating circular
polarizations can also retain antisymmetric correlations. The generator
makes no claim to full atmospheric statistics. Reproduce the coefficient
selection with target `build-wind/wind-temper`, the independent comparison
with `build-wind/wind-coherence` and the phase fit with
`python3 research/wind/pulse.py`.

## 6. Does separated air rise back up the lee face?

[Multi-lidar observations at Perdigão, §§4.1–4.2](https://acp.copernicus.org/articles/19/2713/2019/acp-19-2713-2019.html)
show median reverse speeds of 1.4–2.0 m/s across three transects, mean
extent 697 m and depth 157 m in a valley with roughly 200 m relief
between two ridges. Reversals were more frequent in stronger winds.
[The 2026 stability measurements](https://wes.copernicus.org/articles/11/883/2026/wes-11-883-2026.html)
show how poorly a single near-surface observation can constrain conditions
higher up. This approximation represents moderate winds in weakly
stratified air. It does not infer a temperature profile.

Use candidate separation points from the same upwind terrain reads.
Steep lee slopes with flatter or descending terrain beyond the summit
receive high weight. Each candidate with height H generates a clockwise
cell in the vertical plane aligned with the mean wind. In coordinates
centred 2.1 H downstream and 0.63 H above local ground, with half-width
2 H and half-height 0.63 H, differentiate the positive part of
(1 − x² − z²)³ to recover both velocity components. The off-diagonal
strain modulates the small-scale gust field. A slow modulation in time
and distance along the ridge varies the roll strength. The cell dimensions
and gains are authored scale choices. Blending cells of changing size
does not preserve exact two-dimensional incompressibility.

The first additive prototype reversed flow locally but retained the
negative vertical velocity of the attached stream throughout the roll.
Now attached air loses a fraction of its downwind and vertical motion
in each overlapping cell. Fractional survival multiplies, equivalent to
exponential decay in total coverage. The along-ridge flow is preserved.
The original peak-horizon trigger could react to a single nearby cliff
even when the active roll was far away. Applying the horizon gate per
candidate and switching to continuous attenuation reduced the worst
second difference divided by tick duration at 140 m AGL from 137.3 to
6.56 m/s² over Olden and 63.65 to 31.97 over Fjord in the §4 test.
At 50 m AGL the 99.9th percentile wind change per tick was 0.082 m/s
at Olden and 0.087 m/s at Fjord, including gusts.

The [ridge fixture](../../tests/wind.cpp) has a single 180 m triangular
ridge with a 0.9 grade and an 8 m/s reference at 10 m above open sea.
Each point averages 220 observations across about 30 minutes. At 55 m
AGL the strongest reverse flow measured 1.86 m/s and the strongest
lee updraft 0.57 m/s. Mean reversal spanned 310 m. At 130 m AGL all
points maintained forward flow. These are scale checks only. The single
ridge, coastal roughness and height-specific extent differ from the
multi-lidar geometry and its full recirculation envelope.

## 7. How do thermals breathe, tilt and return their air?

[Allen's NASA updraft model, equations 11, 12 and 19](https://ntrs.nasa.gov/api/citations/20060004052/downloads/20060004052.pdf)
sets useful scales for rising velocity, diameter and encounter frequency.
[Leipzig lidar measurements](https://acp.copernicus.org/articles/10/7845/2010/)
give a wider range of 1–2 drafts per boundary layer depth with a typical
mean speed of 0.5–0.7 m/s. Event definitions differ between studies.
[Dual-scanning lidar](https://amt.copernicus.org/articles/16/5103/2023/)
adds the low-altitude convergence signature.
[Mountain LES](https://rmets.onlinelibrary.wiley.com/doi/10.1002/qj.4551)
and the [2026 flight and WRF comparison](https://link.springer.com/article/10.1007/s00703-026-01215-x)
show why a single bank of identical vertical columns would be limiting.
[FAA glider weather, chapter 9](https://www.faa.gov/regulations_policies/handbooks_manuals/aviation/glider_handbook/gfh_chapter_9.pdf)
illustrates shear tilt. The sunlight and velocity scalings represent
a dry-weather scene without forecast inputs.

**Source selection.** Use one jittered candidate per 320 m square, with
a [PCG permutation](https://jcgt.org/published/0009/03/02/). Its position
stays fixed in world coordinates through camera movement and weather
changes. A finite search box extends upwind over the maximum tilt and
includes the entire radius of descending air. Candidates that cannot
reach the query are discarded before computing slope and shadow. Heights
below sea level and candidate pixels with four of eight neighbors within
one terrain quantization step cannot generate a plume. This cheap proxy
for raised water can also suppress genuine flat ground.

The game uses a maximum sensible heat flux of 235 W/m² scaled by
incidence on the local 60 m terrain gradient, solar elevation, a soft
six-probe horizon and near-shore attenuation. This choice represents
the order of magnitude of [Alpine daytime fluxes](https://acp.copernicus.org/articles/22/6559/2022/).
The layer depth H in metres rises from 920 to 1420 with the sun's vertical
component. For surface heat flux Q use a dry convective velocity scale
w* = (g H Q / (ρ cₚ T))^(1/3) with T = 287 K. Layer depth, flux,
plume tilts and the 15–25 minute source periods are artistic choices.
Ground moisture, snow, clouds and water temperatures are not simulated.

**[Column velocity](../../engine/wind.thermal.hpp).** For t = height above
the source divided by H, smooth the first and last few percent of the
profile. Use c = t^(1/3), with a cubic rounding of t in the bottom 3%
of the layer to keep derivatives finite. The positive core radius is
0.102 H c (1 − 0.25 t), varying by ±16% between sources. Its target area
mean at full strength is w* c (1 − 1.1 t). A travelling envelope rising
at 2 m/s modulates the strength. The circulation streamfunction is
Ψ = ½ W r² (1 − q)³ inside q = (r/R)² < 1 where R is twice the core
radius and W the central velocity. It vanishes smoothly beyond R.
Differentiation yields the vertical velocity W (1 − q)² (1 − 4 q).
Its area mean over the positive core is (3/4)³ W, and the integral
over the whole disk is zero. The radial velocity −(∂Ψ/∂z)/r accounts
for life cycle, vertical profile and spreading. Shear the coordinates
downwind and push the velocity through the same linear transformation
to conserve volume. Terrain can interrupt this circulation, so the
complete field attenuates plumes in the first 40 m above local ground.

**Checks.** Before regularizing only the very base of a thermal, a
uniform 0.01 offset to normalized height biased core velocity by 3.23%
at one tenth of the layer. With the new transition, 1,024 equal-area
annuli recover the reference core velocity to within 0.00015% at four
heights between 0.10 and 0.65 H. Across eight heights, the maximum
residual mean vertical speed was 3.87×10⁻⁷ m/s. Centred differences
on the tilted and pulsing column gave at most 3.52×10⁻¹¹ s⁻¹ divergence
at a 1 mm half-step before terrain clipping.

The [survey](thermals.cpp), target `build-wind/wind-thermals`, subtracts
night from day to isolate plumes, using 20 eastward tracks of 16 km per
height at 10 m spacing. At 0.4 H above local ground and 25° sun elevation,
count entries into a region with thermal lift above 0.1 m/s. The last
three columns compare exclusion of candidate sources against the game's
[Lakes mask](../../engine/lakes.cpp) at 60 m spacing. An earlier 30 m
four-directional cross suppressed sources only for a relief below 0.25 m.
The new nine-pixel test uses a smaller neighborhood and counts votes, so
a single nearby shoreline height has less effect.

| Surface | Entries / H | Mean in core, m/s | Lake excluded, cross | Lake excluded, 3×3 | Land excluded, 3×3 |
|---|---:|---:|---:|---:|---:|
| Synthetic 2% slope | 1.33 | 0.545 | — | — | — |
| Olden | 0.92 | 0.532 | 67.4% | 97.2% | 0.42% |
| Fjord | 0.95 | 0.512 | 85.1% | 99.4% | 0.24% |
| [Skye](../regions/README.md#skye) | 0.79 | 0.539 | 43.2% | 82.5% | 1.66% |

Skye uses NASA JPL NASADEM Merged DEM Global 1 arc second V001 (2020),
[doi:10.5067/MEaSUREs/NASADEM/NASADEM_HGT.001](https://doi.org/10.5067/MEaSUREs/NASADEM/NASADEM_HGT.001).
Lower entry rates over the islands include ocean crossings, shadow and
the suppression of sources on nearly level pixels. Skye's coarser original
terrain is the weakest case for the lake heuristic. The reference mask
also approximates real water, so this measures agreement with the game.

**Cost.** The velocity field is linear in w*. Evaluating the unit
shape before the horizon test skips up to ten terrain interpolations
and nine lake-test pixels for a candidate outside the plume. In two
interleaved runs on CPU 14, median thermal-only times fell from 261–281
to 169 ns at 45 m AGL and from 319–329 to 205–207 ns at 280 m.
At 700 m the change was 306–313 to 238–241 ns. At 1400 m it was
134–138 to 130–131 ns. The 99th percentile at 280 m went from
906–946 to 713–720 ns. These are averages in 720 blocks of 128 samples
along Olden terrain, after 30 warmup blocks, compiler settings from the
main build. The two versions' accumulated vertical velocities agreed
to ten displayed decimals. Scheduling can dominate isolated tails.

## 8. Where does a 240 Hz flight step sample the wind?

[Time-domain flight simulation](https://www.mdpi.com/2226-4310/11/7/583)
discusses rigid-body and distributed approximations.
[Recent gust pressure modelling](https://www.nature.com/articles/s44172-026-00612-9)
also uses the time history of incidence and pressure.
The game [integrator](../../engine/flight.cpp) applies a single
air-relative velocity through a midpoint force update with actuator
dynamics and separation memory. At trim the aircraft advances 0.521 m
through the air in each tick. To align the query with the force model,
predict the position and time a half tick ahead, using the current
ground velocity. Initialize the aircraft with wind at the exact starting
point so a crosswind adds to ground velocity from the outset.

```cpp
Wind wind;
wind.sun = scene.light.sun;
auto a = launch(p, bearing, slope, bank, 125., wind.sample(field, p, time));
constexpr double dt = Timeline::step;
auto air = wind.sample(field, a.location + a.velocity * (.5 * dt), time + .5 * dt);
integrate(a, pilot, air, dt);
```

The [unit test](../../tests/wind.cpp) flies across the 180 m synthetic
ridge for 18 seconds starting 73,482.5 s into the scene. The state matched
exactly on replay at 240 Hz. Relative to the same integrator run at
960 Hz the endpoint was 1.5 mm away and the attitude differed by 0.00046°.

[Flight survey](flight.cpp), target `build-wind/wind-flight --full`,
uses six fixed routes and three epochs (0, 8,316.275 and 74,272.45 s).
The aircraft flies with neutral pilot inputs for 30 s, or 16 s on the
short fjord skim. The following numbers average the respective per-run
statistics across epochs. Load is relative to the starting trim. Image
shift is the projected movement of the preceding central ray through
a rigidly mounted 1080p camera with a 53° vertical field of view. The
last column measures the change in this movement from one 240 Hz tick to
the next. It excludes parallax, camera mount vibration and stabilization.

| Route | Wind change RMS, m/s² | Wind change p99, m/s² | Load RMS, g | Image shift change p99, px |
|---|---:|---:|---:|---:|
| Ocean | 3.90 | 7.86 | .018 | .0048 |
| Fjord skim | 4.02 | 8.24 | .019 | .0054 |
| Fjord bank | 4.63 | 10.34 | .019 | .0069 |
| Oldedalen | 2.72 | 7.76 | .027 | .0045 |
| Oldevatnet | 5.48 | 11.90 | .031 | .0077 |
| Skye | 7.73 | 16.29 | .049 | .0101 |

The largest change in projected motion was 0.0153 px per tick.
The maximum load change was 0.195 g, and the maximum speed error
relative to trim was 1.59 m/s. These are in-model responses. Airframe
motion data from a comparable Wyvern flight are unavailable.

| Query | Mean endpoint position error, m | Mean velocity error, m/s | Mean attitude error, degrees |
|---|---:|---:|---:|
| Start, 240 Hz | .00940 | .000733 | .001066 |
| End, 240 Hz | .01036 | .000901 | .001177 |
| Midpoint, 240 Hz | .00949 | .000565 | .000661 |
| Midpoint, 480 Hz | .00315 | .000188 | .000218 |

The reference uses 960 Hz midpoint queries. The production 240 Hz
midpoint keeps the lowest velocity and attitude errors at one query
per tick. Start sampling's mean position error is slightly smaller.
The largest midpoint position error at 240 Hz was 0.0299 m. Tests
cover open routes, so they do not establish behavior at cliff contact.

## 9. Would spanwise wind sampling change the roll response?

[NACA TN 4196, page 8](https://ntrs.nasa.gov/api/citations/19930085027/downloads/19930085027.pdf)
defines an effective rolling gust from distributed vertical air motion.
[The 2024 gust model](https://www.mdpi.com/2226-4310/11/7/583)
uses quarter-chord pressure points.
[Recent flexibility experiments](https://link.springer.com/article/10.1186/s44147-026-01183-4)
also show why a rigid estimate has limited applicability to flexible
airframes. This survey only estimates sensitivity to the wind field
for the existing rigid Wyvern.

With chord c(x), normal wind w(x) and moments Mₙ = ∫ c(x) xⁿ dx,
linear strip theory gives the lifting wind ∫ c w dx / M₀ and effective
roll rate −∫ x c w dx / M₂. Starboard updraft rolls the right wing up,
hence the minus sign. [The survey](wing.cpp), target
`build-wind/wind-wing --double`, integrates the actual wing planform.
At a symmetric pair of probes the velocity difference divided by
separation gives a gradient estimate. The two-node spacing that integrates
the quadratic lift term uses offsets ±√(M₂/M₀) = ±3.4439 m. Addition
of a centre probe permits offsets ±√(M₄/M₂) = ±4.8737 m with outer
weights 0.249667 each. This also integrates cubic terms in the roll
gradient. Sampling the actual quarter-chord positions accounts for
dihedral and taper.

| Route | Normal wind RMS error at CG, m/s | With 3 nodes, m/s | Reference gradient RMS, °/s | 2-node gradient error, °/s | 3-node gradient error, °/s |
|---|---:|---:|---:|---:|---:|
| Ocean | .0223 | .0010 | .778 | .110 | .0067 |
| Fjord | .0170 | .0009 | .631 | .061 | .0057 |
| Oldevatnet | .0191 | .0010 | .723 | .055 | .0028 |
| Skye | .0337 | .0015 | 1.095 | .105 | .0062 |

These RMS values use 48 strips along four 30 s trajectories at a 60 Hz
sampling rate. Using 24 strips changed the reference RMS by under 0.001°/s.
The sensitivity test filters the effective gust over 0.22 s. Free bank
drifts up to 3.05° in 30 s. Adding a one-second linear return to commanded
bank reduces this to 0.16–0.30° RMS, with peaks below 1°. These time
constants illustrate plausible control behavior. They are not identified
aircraft coefficients. The production integration keeps a single velocity
at the centre of gravity. A separate rolling impulse would require a
corresponding control response and replay support.

## 10. Can the terrain queries share a coordinate transform?

[AMD's Zen 4 optimization guide](https://www.amd.com/content/dam/amd/en/documents/epyc-technical-docs/software-optimization-guides/57647.zip)
and [LLVM's vectorizer cost model](https://llvm.org/docs/Vectorizers.html)
motivate separating local arithmetic from sparse elevation reads.
The exposure and potential-flow stencil uses 77 positions. The original
code invoked a world-coordinate terrain lookup at each position. The new
sampler subtracts the terrain origin once and forms every offset locally.
A single bound on the entire stencil lets interior samples skip repeated
boundary tests. At the edges the normal per-probe checks still apply.
Each probe interpolates four 16-bit heights and converts the interpolant
to metres. This amounts to 616 bytes of useful height data per complete
stencil, plus the centre and thermal source reads. Cache-line traffic and
reuse depend on the aircraft trajectory.

Two interleaved runs, 480 blocks of 96 queries each at 60 m AGL, CPU 14,
main compiler flags. Median query times in microseconds follow.

| Reconstruction | Steady flow | Complete field |
|---|---:|---:|
| Original world coordinates | .985–.998 | 2.21–2.36 |
| Local coordinates, per-probe checks | .754–.775 | 1.86–2.04 |
| Local coordinates, whole-stencil check first | .732–.734 | 1.75–1.82 |
| Local coordinates, radii converted in the loop | .756–.965 | 1.92–1.92 |

A separate comparison with 10,000 random headings and locations on each
of Olden and Fjord gave peak speed-vector differences of 6.09×10⁻¹³ m/s
at their original locations, 3.68×10⁻⁹ m/s at a 2²⁷ m origin and
1.31×10⁻⁷ m/s at 2³³ m. Forming a distant *world* point before subtracting
the origin adds rounding error in the original implementation. The
[translation test](../../tests/wind.cpp) gives zero difference on the
synthetic ridge moved by ±2³³ m with exactly representable inputs, steady
wind and seven wind directions. The time-dependent field intentionally
varies with the world position.

## 11. Can the gust modes use several CPU lanes?

[SLEEF's vector math work](https://arxiv.org/abs/2001.09258) and
[LLVM's recent sinpi range reduction](https://lists.llvm.org/pipermail/libc-commits/2025-March/043869.html)
emphasize predictable reduction and small polynomial domains. The
existing kernel already used one folded argument per sine–cosine pair.
A remaining cost was a scalar nearbyint call per wave. On GCC and
Clang, two waves now share a 128-bit vector of double precision values.
Adding and subtracting 1.5 × 2⁵² rounds a bounded phase to integer cycles.
The bound uses the maximum position and travel component and a tested
sum of absolute phase coefficients. Outside it the scalar path retains
the general reduction. Correctness requires IEEE nearest rounding and
ordinary floating-point operation ordering. The project already disables
floating-point contraction. Avoid compiler reassociation in this code.

I compared one, two, four and eight independent scalar sums with different
array layouts. Some isolated loops reached around 320 ns for the gust
kernel. With the full terrain program the compiler did not vectorize
these loops consistently. The four-stream version could take 937 ns
even over open sea. Explicit paired vectors keep the existing table
and compile to packed instructions in the normal build. Across two
interleaved runs, median open-sea time including the neutral profile
dropped from 729 to 366–368 ns. The complete 60 m query dropped from
1.53–1.58 to 1.15–1.21 μs. This optimization retains a general C++
fallback for other compilers and needs no special CPU flags.

**Final stage timing.** The instrumented path in `build-wind/wind --bench`
runs 24 warm-up blocks then 480 timed blocks of 96 queries each. Real
Fjord terrain points follow a 15 km low-level track with clearance
prepared outside the timed section. The Wyvern timing flies a banked
route for 24 seconds between resets. Times are ns per tick, from the
distribution of block averages on one pinned Ryzen 7 7840HS logical CPU,
GCC 13, -O3, system under load. Scheduling and CPU frequency variation
contribute to the tails. These measurements do not include rendering.

| Stage | Median | p95 | p99 |
|---|---:|---:|---:|
| Wind disabled | 4 | 4 | 4 |
| Sea, mean | 19 | 30 | 33 |
| Sea, gusts | 369 | 454 | 600 |
| Terrain, mean | 618 | 768 | 2301 |
| Terrain, gusts and wake | 1017 | 1324 | 3013 |
| Terrain, complete | 1182 | 1460 | 3112 |
| Terrain, complete at 3 km AGL | 588 | 688 | 1141 |
| Aircraft step with wind disabled | 520 | 600 | 2488 |
| Aircraft step with full wind | 1693 | 2125 | 3893 |

At the median the complete low-altitude field costs about 0.28 ms of
CPU time per simulated second at 240 Hz. The controller stores 80 bytes,
the shared 72-wave table 6,336 bytes. The field allocates nothing per
query and holds no history, tiles, GPU buffers or extra copies of the
terrain. The [packed arithmetic test](../../tests/wind.cpp) reached
1.34×10⁻¹⁵ maximum absolute error against direct scalar summation for
640 position/time combinations, including the fallback. The largest
sum of absolute phase coefficients was 0.180. Both the normal GCC build
and Clang 18 compiled the wind code and passed these checks.

## 12. Which terrain surface should the aircraft touch?

[Height-field rendering research](https://graphics.tudelft.nl/~eisemann/publications/Baboud2011HeightField/article.pdf)
compares several interpretations of the same height data.
[PhysX](https://github.com/NVIDIA-Omniverse/PhysX/blob/main/physx/include/geometry/PxHeightFieldSample.h)
makes the diagonal explicit and [Jolt](https://github.com/jrouwe/JoltPhysics/blob/master/Jolt/Physics/Collision/Shape/HeightFieldShape.cpp)
computes normals per triangle. The [statecheck survey](../statecheck/terrain.hpp)
identified a significant difference here between bilinear ground and
the nearest rendered faces.

The engine [patch index order](../../engine/relief.cpp) splits each fine
square along its southwest to northeast diagonal. At level zero there
are four such squares per side of a 10 m terrain interval. Reconstruct
the four vertex heights from one set of four terrain codes. At local
coordinates s,t in a fine square, let D be the mixed difference of
the four source heights in metres. The rendered triangle differs
from bilinear ground by D (min(s,t) − s t) / 16. Its largest magnitude
before clipping to sea occurs halfway along that common diagonal.
The [new surface](../../engine/contact.surface.hpp) supplies triangle
normals and accepts an optional bounded height residual at fine vertices.
The default has zero residual and matches [the near vertex shader](../../shaders/terrain.vert)
before float rounding and camera-relative curvature. The contact geometry
stays fixed when the camera or distant level of detail changes.

[Independent survey](terrain.cpp), target `build-wind/contact-surface --bench`,
scans all source intervals, then checks 100,000 positions per map against
three actual terrain lookups at triangle vertices and barycentric weights.

| Map | Diagonal midpoint difference, m | Bilinear RMS difference, m | Worst barycentric error, m |
|---|---:|---:|---:|
| Olden | −3.354 to +2.896 | .0092 | 4.55×10⁻¹³ |
| Fjord | −4.032 to +3.994 | .0110 | 4.55×10⁻¹³ |
| Skye | −.304 to +.324 | .0007 | 1.14×10⁻¹³ |

CPU 14 median triangle lookup was 13.0–15.1 ns, p99 16.1–20.7 ns,
over 640 blocks of 128 positions. The three-lookup reference used
47.6–49.3 ns at the median. [Unit tests](../../tests/contact.cpp)
also check the normal, sea boundary, translated coordinates, saddle
shape and an explicit fine vertex offset. The terrain is the game's
physical surface. It cannot represent unresolved survey features.

## 13. Which parts of the aircraft could touch?

[Convex Primitive Decomposition for Collision Detection, Knodt & Gao,
2026](https://arxiv.org/abs/2602.07369) compares fits, memory and
simulation time for simple volumes enclosing arbitrary meshes.
[NVIDIA's collider guidance](https://docs.omniverse.nvidia.com/kit/docs/omni_physics/latest/dev_guide/rigid_bodies_articulations/collision.html)
likewise motivates separating render detail from working contact shapes.
For this application the original parametric profiles and control axes
are available. An individual wingtip or propeller can hit a steep slope
while most of the aircraft remains many metres away.

[Build a separate shell](../../engine/contact.hull.cpp) from the aircraft's
loft functions. Retain the wing fillets, fin, underslung pressure head,
oil coolers, stowed hook, wingtip lamps and all nine moving panels.
Split the pieces at joints and the large gull-wing folds. Store local
float positions and three byte indices per triangle. Transform candidate
pieces to local double precision during collision. Cover each rotating
propeller with a tapered, finite-thickness swept solid, including tip
sweep. This assumes running propellers and can report contact between
individual blade passages.

[Shape study](shape.cpp), target `build-wind/contact-shape --bench`,
measures nearest points from principal visual surfaces to their matching
parts. For the propeller it also ray casts an axial line at eight phases
per 15° sector and tests distance outside the volume. Finally it compares
the contact support plane against the full render geometry over 2,048
Fibonacci directions and the six cardinal directions, at neutral and two
opposite full deflections with brakes out. The reference rotates control
points independently by Rodrigues' formula and uses exact circular blade
support at each radius. These sampled tests characterize the approximation.
They do not guarantee that the shell encloses every visual detail.

The first version had 989 vertices. On the 518-direction subset the
largest late plane contact was 204 mm at a nose-up attitude, traced to
the absent hook. A local wing error of 1.396 m came from the fillet.
Solving both revealed the cooler, pressure head and the rounded tip
profile as the next limiting shapes. The final hull has 27 components,
1,567 vertices and 2,720 faces, occupying 29,136 bytes including fixed
capacity. The reference aircraft on this build had 112,871 vertices
and 165,992 faces. Unit tests check index validity, component bounds
and all control groups. Sampled extreme positions reach 7.276 m from
the centre within an 8 m broad-phase sphere.

| Measurement | RMS mm | 95th mm | 99th mm | Largest mm |
|---|---:|---:|---:|---:|
| Complete aircraft plane support, neutral | 3.05 | 7.15 | 9.49 | 12.59 |
| Plane support, positive controls | 2.93 | 6.91 | 9.37 | 12.33 |
| Plane support, negative controls | 3.06 | 7.28 | 9.49 | 12.44 |
| Outside swept propeller volume | 2.56 | 6.98 | 10.36 | 12.53 |
| Wing to shell | 10.66 | 25.00 | 33.59 | 46.87 |
| Horizontal stabilizer to shell | 5.34 | 11.01 | 22.03 | 30.59 |
| Fin to shell | 7.13 | 16.71 | 25.30 | 31.20 |
| Fuselage to shell | 19.71 | 36.49 | 47.61 | 106.00 |

Worst plane support was 12.59 mm late at the elevator and 2.35 mm
early in the positive controls test. Local errors on concave interfaces,
notably the front intake, exceed the planar errors. The test on
CPU 14 over 256 repeated constructions measured median 39.84 µs,
p95 45.20 and p99 54.25. The runtime keeps one shared immutable
shell. There is no dynamic allocation in its construction.

## 14. Reject flight well above terrain before moving any triangles

[Jolt's collision architecture](https://github.com/jrouwe/JoltPhysics/blob/master/Docs/Architecture.md)
distinguishes sweeping a shape through the world from overlap at a pose.
[Bullet's heightfield](https://github.com/bulletphysics/bullet3/blob/master/src/BulletCollision/CollisionShapes/btHeightfieldTerrainShape.cpp)
maps a working box to candidate cells. One swept aircraft at 240 Hz
typically covers just a few survey intervals. The [first test](../../engine/contact.bounds.hpp)
uses the maximum original altitude code over a clipped rectangle.
Each fine vertex is a convex combination of four source vertices, so
this encloses every fine triangle. A bound on future residuals can
increase this ceiling. Flat positive plateaux and fully submerged
cells permit a plane test. Include sea level when crossing the boundary.
This needs neither a min-max pyramid nor a second copy of the atlas.

[Bounds study](bounds.cpp), target `build-wind/contact-bounds --bench`,
uses an 8,192 × 12,288 translated atlas with four populated regions and
two sea tiles. For each of 16,384 random horizontal steps per populated
region at 125 m/s, compare the bound against every touched fine cell
and eight independent points within the rectangle. All 65,536 sweeps
and 524,288 point checks satisfied the bound.

| Region | Mean 16-bit reads | Cleared at 15 m AGL | Cleared at 25 m AGL | Cleared at 50 m AGL | Excess above fine bound |
|---|---:|---:|---:|---:|---:|
| Fjord | 13.21 | 62.26% | 93.23% | 99.46% | 1.80 m |
| Olden | 13.17 | 71.62% | 94.43% | 99.56% | 1.49 m |
| Skye | 13.23 | 98.52% | 99.86% | 100% | .23 m |
| Dunes | 13.19 | 96.54% | 100% | 100% | .55 m |

On CPU 14, median/p95/p99 over 512 blocks of 96 nearby steps measured
23.17/31.20/33.60 ns for this bound, 246.41/308.81/357.23 ns for
explicit fine cell maxima. At 15 m AGL fine maxima cleared 75.42%
on Fjord. Both leave all flight below 8 m as candidates because
the first box is expanded uniformly by aircraft radius.

## 15. Rotating the body and control surfaces within a tick

[Ferguson et al., Intersection-free Rigid Body Dynamics §5.1](https://ipc-sim.github.io/rigid-ipc/assets/rigid_ipc_paper.pdf#page=7)
uses an upper bound on deviation from a chord to enclose a curved
trajectory with linear CCD. Here the aircraft centre is interpolated
linearly, the body by shortest quaternion arc, and each joint angle
linearly. The [motion bound](../../engine/contact.motion.hpp) follows
directly from differentiating that specific motion. It describes
interpolation between states. It cannot infer an extra complete roll
or additional acceleration within those endpoints.

Consider a body turn θ and signed hinge change δ over a unit tick.
Let R bound the distance of a piece from the aircraft origin and
r bound distance to its hinge axis. Each hinged vertex moves on a
circle in a plane perpendicular to the hinge. The closest point on
the axis to that vertex is the circle centre. Project each circle
onto the three coordinate axes for the entire aircraft box, and
onto the plane normal to the hinge to find the farthest possible
radial coordinate. This gives bounds covering all hinge angles,
including those between control positions.

For a point on the moving piece, the norm of the second derivative
with respect to tick fraction is at most

    M = R θ² + r (2 θ |δ| + δ²).

The mixed term covers simultaneous hinge and body rotation. Chord
interpolation on a subinterval of duration d has positional error
bounded by M d² / 8. This follows by the second derivative remainder
on any scalar projection of the 3D trajectory. Expand the union of
endpoint boxes by this amount plus 10 nm for local rounding. Fixed
pieces have r = 0. For the aggregate box, freeze the intermediate
hinge positions and apply the body term only, as the box already
encloses all control angles. The approach also supplies a bound on
displacement from rotation alone, (R θ + r |δ|) d.

[Rotation study](motion.cpp), target `build-wind/contact-motion --bench`,
uses 1,024 random poses, opposite quaternion signs, independent Rodrigues
joint rotations, 240 Hz and up to π radians per step, and random
subintervals. All 6,418,432 vertex samples stayed within their component
and aircraft boxes and their chord error bounds. The greatest chord
error divided by its bound was .999965. Direct and composed positions
agreed to 3.25×10⁻¹¹ m. Full-circle bounds give R ≤ 7.276 m and
r ≤ .868 m. At 4.4 rad/s reversing all sprung controls at 240 Hz,
the peak padding was .305 mm on fixed pieces and 1.140 mm at the rudder.
The extra bounds occupy 560 bytes, bringing the shared shell to 29,696.

Building endpoint transforms and the aggregate box used median
58.55 ns, p95 63.25 ns, p99 296.97 ns on CPU 14. Building all 27
component transforms and boxes used median 1.271 µs, p95 1.587 µs,
p99 2.259 µs. Each timing uses 512 blocks of 64 steps with changing
orientation and brakes.

## 16. A fast path for sea, open lakes and other uniform planes

[Bullet continuous convex collision](https://github.com/bulletphysics/bullet3/blob/master/src/BulletCollision/NarrowPhaseCollision/btContinuousConvexCollision.cpp)
combines projected linear and angular closing bounds for moving shapes.
For a fixed horizontal plane the minimum height of each moving triangle
occurs at a vertex. The [specialized test](../../engine/contact.plane.hpp)
visits each shared vertex once and uses the vertical component of §15's
curvature bound. Pure yaw about world vertical adds zero vertical curvature.

With endpoint clearances a and b and k = M d² / 2, actual clearance
is bounded below by the parabola

    L(u) = a − (a − b + k) u + k u²     0 ≤ u ≤ 1.

Its smaller root gives an earliest possible touch, evaluated with the
conjugate form to limit cancellation. If the upper and lower bounds
there differ by more than 20 nm, split in half. Search earlier times
first and stop processing vertices that cannot improve the earliest
hit. For translation the parabola reduces to a line. The final witness
uses the actual moving vertex projected vertically onto the plane.

[Plane study](plane.cpp), target `build-wind/contact-plane --bench`,
uses an independent oracle for linear drift plus rotation about a
horizontal axis. Solve stationary points analytically, then bisect
monotone intervals, including exact tangencies and 3 µm near misses.
On 100,000 trials the solver found all 42,069 contacts, rejected all
57,931 clear cases, and never reported contact later than the oracle.
Largest actual clearance at the reported hit was 19.89 nm. Maximum
early time at 240 Hz was .00020 µs for crossings and 126.79 µs for
tangencies. Timing of a grazing contact is ill-conditioned because
vertical speed vanishes there. Reducing the plane-only roundoff margin
from 10 nm to 4 pm and refinement threshold from 2 µm to 20 nm reduced
the worst tangency error from 3,661 µs on this test.

CPU 14 median/p95/p99 for full single-vertex test cases including
body and hinge preparation were 249/317/2,078 ns in 512 batches of
48 deliberately difficult arcs. Normal gameplay transforms are shared
by a whole piece, and broad-phase culling can reject it entirely.

## 17. Can two clear endpoints hide a ridge crossing?

[Eberly, Method of Separating Axes, §§4–7](https://www.geometrictools.com/Documentation/MethodOfSeparatingAxes.pdf)
derives moving convex intersection intervals. [Wang et al., Tight
Inclusion](https://continuous-collision-detection.github.io/tight_inclusion/)
show why testing degeneracies and measuring both types of error matters
for continuous collision detection. Use the fixed orientation case as
a primitive. Rotation follows separately.

The [terrain cast](../../engine/contact.wedge.hpp) treats each terrain
triangle as the top of a solid extending downward, so a buried wing
already counts as contact. Swap X and Y on upper triangles. In local
coordinates all horizontal footprints now satisfy 0 ≤ y ≤ x ≤ 2.5 m,
with z ≤ gₓ x + gᵧ y. Along every upward axis the terrain support is
the largest projection of its three vertices. A horizontal axis has
both finite bounds. Downward support is infinite.

Intersect time inequalities for the top, three sides, aircraft triangle
normal and the cross products of its three edges with the four distinct
terrain edge directions. No normalization is necessary. Recover a
witness only after the interval survives by clipping the projected
aircraft face to the horizontal footprint, then minimizing the linear
clearance on that polygon. This handles a crossing edge even if all
three aircraft vertices lie outside the footprint.

[Independent oracle](wedge.cpp), target `build-wind/contact-wedge --bench`,
forms a three-variable linear program from two aircraft barycentric
coordinates and time. Enumerate intersections of triples of constraint
planes using extended precision. Across 100,000 trials including vertical,
coplanar, small, degenerate, grazing, high-speed and stationary triangles,
both methods counted 44,816 contacts. Zero missed contacts, false alarms,
late hits or absent witnesses. Largest early bias was 5.95×10⁻⁹ of an
interval, largest witness clearance 5.0×10⁻¹⁰ m. CPU 14 median/p95/p99
for the interval test were 96.04/112.24/128.91 ns over 512 blocks of
128 trials. This is floating-point geometry with measured margins.
It does not supply an exact arithmetic guarantee.

## 18. Turning an aircraft triangle against a ridge

[IPC Toolkit nonlinear CCD](https://ipctk.xyz/cpp-api/ccd.html)
and [Ferguson et al.](https://ipc-sim.github.io/rigid-ipc/assets/rigid_ipc_paper.pdf#page=7)
motivate bounding departures from linear motion, pruning and subdividing
uncertain intervals. The [rotating cast](../../engine/contact.arc.hpp)
adds a second bound to use the exact translating primitive of §17.

For each coordinate let l and h be the minimum and maximum endpoint
displacements of the triangle's three vertices. Translate a fixed
triangle with displacement (l + h) / 2. Choose its constant offsets
to match all three chord midpoints. Then every coordinate differs
from its own chord by at most (h − l) / 4. Add the §15 rotation
remainder to the largest such component bound to get e. Every point
on the real triangle lies within the corresponding translated point
plus the box [−e,e]³. Moving each terrain half-space outward by that
box's support yields another triangular wedge, southwest corner
(−3e,−e), side increased by 4e. Run the exact translation test on it.
Only candidate time intervals need further refinement.

On a surviving interval, clip earlier by the endpoint chord of each
support minimum minus motion error. A minimum of linear functions
is concave, so this is a lower bound. On a near miss, use curvature
projected on the specific face normal. If the chord at entry already
gives a witness inside the original footprint within tolerance, accept
it directly. Otherwise refine until e (1 + |gₓ| + |gᵧ|) ≤ 25 µm,
searching earliest intervals first. Camera location and timestep
frequency do not set these spatial tolerances.

[Rotating study](arc.cpp), target `build-wind/contact-arc --bench`,
uses 12,000 triangles from the aircraft shell, including 5,999 with
a guaranteed interior contact. Independent static geometry tests
aircraft and terrain vertices and crossed projected edges. A 128-step
scan with the known planted times found 8,806 hits. The rotating cast
found 8,843, including 3,172 with both endpoints clear. Adaptive probes
following the candidate entry verified all 37 additional brief hits.
No sampled hits were missed or late. All candidate times passed an
independent 60 µm overlap check, maximum early bias .000693 of a tick
against verified brackets. A finite temporal oracle cannot rule out
additional undetected intervals.

A deliberate 40 µm parallel near miss in a 2.7 rad yaw exposed
excessive conservative expansion. Isotropic padding took 3,628 µs for
one triangle. The projected test reduced it to .140 µs. At .01 rad
per tick this case dropped from 14.165 to .105 µs. Across the randomized
study, median/p95/p99 per rotating triangle pair were 1.131/1.538/1.755 µs
on CPU 14 in blocks of 24. These include constructing the test poses.

## 19. Sweeping a complete aircraft through the atlas

[Jolt's heightfield visitor](https://github.com/jrouwe/JoltPhysics/blob/master/Jolt/Physics/Collision/Shape/HeightFieldShape.cpp)
uses a cast's bounds to visit ranges and discard work beyond a known
impact. [PhysX heightfield utilities](https://github.com/NVIDIA-Omniverse/PhysX/blob/main/physx/source/geomutils/src/hf/GuHeightFieldUtil.cpp)
also restrict tested triangles by local bounds. The [runtime query](../../engine/contact.cpp)
has one aircraft, a regular grid, and typical horizontal displacements
of half a metre. Process unusually long segments in chronological order
with at most two source cells' displacement per axis. This bounds the
search to a strip through the atlas. Skip long ocean intervals as a unit.
Stop once the earliest contact lies before the next interval.

For each surviving component, transform its vertices lazily, after
finding a fine cell tall enough to reach it. Store both endpoints of each
candidate vertex once. Each byte of rejection flags encodes the four
square sides, both diagonal sides and both sloping top planes. A flag
requires separation at both endpoints plus enough clearance for the
rotation bound. Intersect the three vertices' flags to skip a face,
then use §18 only on surviving triangle pairs. One component needs
up to 9,216 bytes of endpoint scratch and 192 bytes of flags. All are
on the call stack. There is no per-aircraft terrain acceleration structure.

[Unit tests](../../tests/contact.cpp) exercise both wings, tail, fin,
spinner, running propeller, initial overlap, endpoint contacts, a
rolling tip between clear endpoints and a 200 m step across a single
10 m source ridge. [Atlas study](trace.cpp), target
`build-wind/contact-trace`, loads a translated 2×3 atlas with five
populated regions and one open-sea region (201,326,592 bytes of codes).

* All 6,528 wet seam and exterior crossings at 2.15 m remained clear,
  and the 34 descents through sea level hit the water.
* In 3,000 survey casts, 318 had a vertex at or below ground at one
  of three sampled poses. All 318 were detected by that time. Largest
  witness height error was 56.11 nm. All normals were upward and unit.
* For 120 planted crossings of sloping planes across four-tile seams,
  descent exceeded an upper bound on support changes from body and
  control motion. The planted time was therefore the first contact.
  Maximum timing error was .00003838 of a step, largest witness gap
  92.3 nm and largest normal error zero. These planes were synthetic
  edits to the test process's private atlas in memory.

The first version on CPU 14 used the following elapsed times in µs
for single queries, 512 randomized positions per height over Fjord
and Olden. These include the clock overhead and cold survey data.

| Height | Median | p95 | p99 | Hits |
|---|---:|---:|---:|---:|
| 100 m | .180 | .371 | .461 | 0 |
| 25 m | .161 | .401 | 2.435 | 0 |
| 15 m | .190 | 2.114 | 4.218 | 6 |
| 5 m | 2.093 | 17.774 | 24.656 | 106 |
| 3 m | 6.372 | 22.373 | 29.386 | 310 |
| 3 m level over sea | .060 | .080 | .100 | 0 |

Contact is with terrain and the mean water plane. Animated wave crests,
trees, buildings and other scenery have no collision volume in this API.

## 20. Recovering render shoreline guards without another atlas

The displaced terrain shader tests whether the lake mask is positive
at each of four source vertices. Its [5×5 filter](../../engine/lakes.cpp)
contains strictly positive taps. Even the centre weight remains positive
after subtracting one. Therefore the guard means a source run intersects
the rectangular filter footprint. [Run-length binary morphology](https://docs.opencv.org/4.x/df/def/group__ximgproc__run__length__morphology.html)
is a natural fit for these connected lake surfaces.

[ContactLakes](../../engine/contact.lakes.hpp) sorts existing upload runs
within each row and stores two 16-bit bounds per interval plus a 32-bit
offset per row. A six-row search forms all four shifted rectangular
tests. No flood fill, second texture or readback is needed for contacts.
The no-mask fallback protects the ocean only.

[Guard validation](guards.cpp), target `build-wind/contact-guards`,
compared all 100,663,296 R8 values of a 3×2 atlas with five populated
regions. All 721,634 positive and all remaining negative classifications
matched. The 281 lakes used 21,738 runs. The compressed index used
119,724 bytes versus 100,663,296 bytes for the dense reference. CPU 14
preparation took median .079 ms, p95 .115, p99 .191 over 64 builds.
Four-corner lookups including randomized index generation took median
31.54 ns, p95 35.45, p99 71.16 in 512 batches of 128.

## 21. Matching the newly displaced near mesh

The renderer now evaluates [bounded sub-grid erosion](../erosion/README.md)
at the quarter- and half-cell vertices. [Shape-preserving bicubic
interpolation](https://epubs.siam.org/doi/10.1137/0726013) motivates
respecting source ranges. This engine's bounded warp and inverse are
specific to its [erosion implementation](../../engine/erosion.hpp).
Keep §14's source extrema, since every displaced vertex remains within
its original four corner extrema. Use [the same tangents, warp, guards
and phase](../../engine/contact.detail.hpp) on candidate sub-grid
vertices, then intersect the actual triangular faces. The runtime
stores only 64 tagged fine samples and the latest prepared coarse cell
per active near sweep. The tags use absolute fine coordinates.
No state survives the tick. The reference level stays at 2.5 m,
independent of camera position or later patch morphs.

[Contact detail test](detail.cpp), target `build-wind/contact-detail`,
compares 65,536 positions in each region against
`erosion::ground(field,x,y,water,.25)` with a full mask.
`contactHeight` agreed exactly. Cached vertices and barycentrics agreed
within 3.25×10⁻¹¹ m. All 768 descents near lake shores hit, with
largest surface gap 24.65 nm. These are CPU comparisons. See the
[separate CPU/GPU parity tests](../erosion/README.md) for FP32 errors.

| Region | Largest difference from earlier linear mesh | Largest error omitting lake guard |
|---|---:|---:|
| Fjord | 9.564 m | 2.186 m |
| Olden | 9.477 m | 1.788 m |
| Skye | 2.168 m | .462 m |
| Dunes | .627 m | 0 |
| Canyon | 11.072 m | 0 |

Running §19 again with displaced vertices, 3,000 casts each at 125 and
1,050 m/s detected all 323 and 357 sampled hits respectively. Largest
witness gap was .246 µm. All wet margins and 120 planted seam crossings
passed. At 1,050 m/s the displacement per physics tick is 4.375 m.
Median/p95/p99 in µs on CPU 14 were .040/.160/.250 at 100 m AGL and
7.494/113.895/189.758 at 5 m AGL. At 125 m/s they were .040/.060/.180
and 5.200/26.520/37.911. The fixture samples displaced height immediately
before each cast, warming more survey data than §19. The low-altitude
test includes initial overlaps and full strikes. These remain the most
expensive cases.

## 22. Recovering a few hundred metres over a strike

[ArduPlane's terrain following](https://docs.ardupilot.org/plane/docs/common-terrain-following.html)
uses a terrain lookahead, and [PX4 fixed-wing return](https://docs.px4.io/main/en/flight_modes_fw/return)
separates minimum altitude from horizontal navigation.
[ETH Zürich's terrain-navigation project](https://github.com/ethz-asl/terrain-navigation)
plans dynamically feasible routes in mountainous terrain. This game's
restart has a different advantage. At the instant of recovery we can
choose an initial heading and a modest flight path angle without having
to fly a turn first.

[Recovery](../../engine/contact.recovery.cpp) tries the strike's actual
XY and incoming yaw first. The default elevation is 300 m over the
struck terrain. It can rise to 350 m before requesting a climb of up to
5°. The search tests progressively larger heading changes in 7.5°
increments in both directions. Each candidate scans contiguous elevation
spans in a widening fan extending 25 m behind the origin and 1,325 m
ahead. Its half-width in metres is 36 + .13 times the forward distance.
The scan uses the same source bounds as §14, requests 90 m clearance
and credits only 75% of the climb after a 25 m lead-in. No scratch grid
or heap allocations. If all directions fail, the fallback tries 64 m
offsets away from or along the cliff. A closed bowl may require a higher
launch to clear the least demanding rim.

[Recovery study](recovery.cpp), target `build-wind/contact-recovery`,
flies boosted 1,050 m/s impacts on five real regions and open sea,
including uphill approaches. After each it launches wings level at
125 m/s, followed by 2,400 neutral-control ticks under changing wind.
All 192 cases stayed at the strike XY, 300–350 m above it. 166 retained
their heading, 25 started in a shallow climb. No second strike occurred
within the required eight seconds or over the full ten. Minimum measured
clearance was 85.057 m. These are empirical margins for the default
flight and atmospheric models. Pilot intervention, future obstacles and
extreme wind can change them.

In `--bench` on CPU 14, 1,024 sites again stayed at the exact XY and
within the 300–350 m band. 896 retained yaw and 139 climbed.
Recovery cost in µs was 21.260 median, 179.618 p95, 323.980 p99 and
639.706 maximum. The isolated controller test also entered the sea at
boost speed, restarted within two ticks at +300 m, retained mount 3,
cleared boost, flew eight seconds, replayed 1,922 ticks with 0 m endpoint
difference and retained the deliberate route reset.

## 23. Clear sight from the external cameras

[Unity Cinemachine](https://github.com/Unity-Technologies/com.unity.cinemachine/blob/main/com.unity.cinemachine/Documentation~/CinemachineDeoccluder.md)
uses raycasts and a configurable response to occlusion.
[Amanatides and Woo](https://www.eecs.yorku.ca/~amana/research/grid.pdf)
advance a ray in grid order.
[Recent work on heightfield traversal](https://www.dgp.toronto.edu/~hsuehtil/pdf/diff_hpt.pdf)
also studies acceleration structures and differentiability. A short
17.4 or 22 m chase boom through our fixed triangulation permits a direct
solution without a hierarchy, iterative occlusion correction or a query
budget tied to distance.

[Camera lift](../../engine/contact.camera.cpp) rejects clear booms using
the same coverage bounds as the aircraft. It merges the sorted ray
crossings with x, y and x−y grid lines. The last family corresponds to
the SW–NE split. On each face, clearance is affine in the ray parameter
t. Lifting the camera by L adds tL. The required correction therefore has
form c + k/t, monotone for t > 0. Take the greatest required lift at the
crossings and at the eye. The same test applies to the sea plane by
taking the larger of terrain and zero. The requested .60 m vertical
margin tapers if the target has less clearance. A buried target cannot
have an unobstructed ray. This is a centreline constraint, leaving
frustum corners and scenery outside its scope.

[Independent clipping test](camera.cpp), target `build-wind/contact-camera`,
clips against all triangles in the ray's XY bounding rectangle and uses
the dense erosion and lake reference. Over 40,960 paths starting 1–9 m
above the five regions at translated ±2²⁸ m origins, 12,101 needed
more than 1 mm of lift. The largest lift error was .754 µm. Former eight
bilinear taps fell short by over 1 mm on 4,124 paths and lifted by
over 1 mm too much on 3,266 paths. The most extreme insufficiency was
47.61 m of camera-end displacement, amplified by a steep near-target
obstruction. Random boom origins deliberately include locations too
close to cliffs for the full aircraft.

On CPU 14, `--bench` at 8,192 randomized Fjord positions measured
median/p95/p99 in µs of .211/.391/.561 for the eight old taps,
3.136/4.899/5.440 for full displaced traversal at 1–9 m and
.170/.301/.411 for the new path at 101–109 m. The latter still finds
some genuine obstructions, which a clearance-only threshold would skip.
The external camera test runs once per displayed frame.

## 24. Wing deployment during exploration boost

The fictional boost rotates the outer wing up to 15° aft after control
deflection, with a smooth transition over the airbrakes. In [nonlinear
continuous collision detection](https://cims.nyu.edu/gcl/papers/2021-RigidIPC.pdf)
one can bound the error of linearizing curved trajectories, then use
separation larger than that error to reject candidates. The current
[IPC Toolkit](https://github.com/ipc-sim/ipc-toolkit/releases)
exposes nonlinear trajectories and interval bounds. The known sweep law
lets us bound second derivatives analytically through all three nested
rotations.

[Motion](../../engine/contact.motion.hpp) composes one rigid transform
for each outer panel, aileron and pitot. All [transition
stations](../../engine/contact.hull.cpp) follow the renderer's seven
span strips and use [the same sweep](../../engine/sweep.hpp) at the
deflected position. For constant hinge rate a and reach R, hinge speed
and acceleration bounds are H = |a|R and A = a²R. Bound the derivative
of the blend coordinate using the hinge axis component perpendicular
to the span. Cubic smoothstep has first and second derivative bounds 1.5
and 6 over the unit span. Differentiating the product of boost and blend
gives sweep rate and acceleration bounds S and D. With pivot distance B,
the combined local speed is at most H + BS and local acceleration at
most A + 2SH + B(S² + D). The body rotation adds curvature and twice
the product of angular speed with local speed. These bounds cover
simultaneous roll, deployment and brake motion with linear changes in
boost and hinge angle. The transition strip's endpoint boxes also
expand by the largest deployment arc length.

The original two span endpoints at full sweep and full brakes gave
29.52 mm RMS and 86.53 mm maximum nearest-surface distance for 1,260
transition mesh vertices. Matching all seven strips reduced those to
8.18 and 21.04 mm. A four-interior-station approximation gave 10.13 and
34.65 mm. Sharing the two coincident trailing-edge points saved 110
vertices with unchanged triangles and measured gaps. The shell now has
29 independently culled pieces, 1,661 vertices and 3,080 faces.

[Motion](motion.cpp) checked 6,803,456 sampled points against independent
Rodrigues deflections followed by the visual sweep. Maximum transform
discrepancy was 6.51×10⁻¹¹ m. No whole-body, piece, axis or chord bound
failed. [Rotating casts](arc.cpp) verified 8,577 contacts in 12,000
trials, including 3,090 hidden between clear endpoints. None were late
or outside the 60 µm tolerance. [Real terrain](trace.cpp) yielded 323
detected versus 323 sampled overlaps at cruise and 355 versus 354 at
1,050 m/s, with no sampled misses and peak surface discrepancy .246 µm.
All 120 planted seam cases passed. Repeating §22 with full wing
deployment at impact, 169 of 192 trials kept their original heading and
20 climbed. All stayed above the strike XY at +300–350 m. Minimum
clearance during ten seconds of neutral flight was 93.004 m.

The immutable shell occupies 32,160 bytes. CPU 14 construction took
49.83/71.83/80.93 µs median/p95/p99 over 256 builds. Across 12,324
support planes against a 133,624-vertex render mesh in six poses,
including full deployment, worst per-pose RMS was 3.34 mm. Maximum
early and late differences were 2.351 and 12.591 mm respectively.
Full-speed 5 m AGL random casts measured 8.676/123.253/192.052 µs,
including 134 impacts among 512 queries. At 100 m the corresponding
times were .050/.170/.261 µs including timer overhead.

## 25. Reducing the cost of fast mountain strikes

The [scalable CCD benchmark](https://continuous-collision-detection.github.io/scalable_ccd/)
emphasizes evaluating broad rejection and time accuracy together.
Instrumentation of 2,048 boosted 5 m AGL trials showed 1,428 average
triangle cast visits on impacts occurring after the start. Only 68
reached the separating-axis test. The main cost was classifying faces
whose horizontal and vertical overlap occurred at different times.

[The new culling step](../../engine/contact.cull.hpp) limits each
terrain peak to the part under the moving component. The only possible
maxima are rectangle corners and intersections with the diagonal.
Interpolate the component's endpoint minima and maxima, expanded by its
rotation allowance, to find the times of possible overlap with that
piece of terrain. Only these times contribute to the vertex rejection
flags. The final curved-trajectory test still uses the original
endpoints. Visit cells from the approach side and shorten the remaining
trajectory after a hit. The prototype reduced the mean cast visits from
1,428 to 199. Additional sweep-normal projection tests cost more time
than they saved.

[Pruning test](prune.cpp), target `build-wind/contact-prune`, verifies
65,536 rectangles against independently interpolated vertices and
262,144 planted points inside perturbed motion chords. All bounds
passed. The largest rectangle surplus was 10 nm. On the full six-region
2×3 atlas, [contact-trace](trace.cpp) passed 6,528 wet steps, 120 seam
crossings and 3,000 real casts each at 125 and 1,050 m/s. All 336 and
367 sampled impacts were detected. Largest witness error was .131 µm.
[Contact-recovery](recovery.cpp) on all six regions kept the impact XY
and +300–350 m altitude on 192/192 boosted impacts, retained 156
headings, and cleared terrain by at least 83.884 m across ten seconds.

A paired CPU 14 comparison used [the trace generator](trace.cpp),
4,096 positions per condition, speeds 1,050 then 125 m/s, heights 5, 3,
15 m in that order, first two atlas tiles, cycling method order.
All 24,576 hit/miss decisions agreed. Changing traversal order shifted
some contact fractions by up to 8.65×10⁻⁵ of a tick. The time figures
below include existing overlaps, hits and misses.

| 5 m AGL | Original median/p95/p99 µs | Pruned median/p95/p99 µs |
|---|---:|---:|
| 1,050 m/s | 8.43 / 130.26 / 200.91 | 6.52 / 51.01 / 73.66 |
| 125 m/s | 3.97 / 24.14 / 33.89 | 3.51 / 16.96 / 24.29 |
