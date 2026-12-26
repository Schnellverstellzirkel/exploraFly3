# Sky radiometry and reflected daylight

This lab separates sampling error, transport approximations, spectral conversion and camera response. All optical lengths here are kilometres. A unit, collimated beam at the top of the atmosphere supplies normal irradiance. The solar white of the renderer is linear RGB (1, 0.982, 0.965). All values in this document include that white unless explicitly marked. Measurements predate other teams' subsequent terrain, water and camera changes. Terrain in the matched views is adapted from © Kartverket under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See [the terrain sources](../../assets/SOURCES.md).

## Scope

- [Hillaire's scalable atmosphere](https://sebh.github.io/publications/egsr2020.pdf) describes the small isotropic multiple-scattering table used as a starting point. The approximation integrates light over a sphere and assumes a feedback factor common to higher orders. [Bruneton's definitions](https://ebruneton.github.io/precomputed_atmospheric_scattering/atmosphere/functions.glsl) separate diffuse irradiance, surface return and atmospheric scattering. A spherical mean and a cosine-weighted irradiance serve different purposes.
- [The Prague sky model](https://cgg.mff.cuni.cz/publications/skymodel-2021/) provides spectral, altitude-dependent sky and attenuation data. [Atmosphere rendering with Mie theory](https://onlinelibrary.wiley.com/doi/full/10.1111/cgf.15010) describes higher-fidelity phase functions and a 15-wavelength precomputation. Here the medium stays fully analytic, with one measured observer projection experiment below. No imported sky imagery, radiance tables or location-specific exposure corrections are used.
- [Adaptive multi-view radiance caching](https://onlinelibrary.wiley.com/doi/full/10.1111/cgf.70051) addresses spatially varying participating media. The sky outside the local volume in this engine is spherically stratified. In this limit a separate sky at the dominant mirror plane is sufficient. Terrain masking of the local atmosphere is a separate issue tested with the haze lab.

## Runtime interfaces

`Sky::frame` returns the disc-integrated normal solar beam in `direct.xyz`, the planet limb in radians in `direct.w`, and the downward diffuse irradiance over π on a horizontal surface in `ambient.xyz`. Exposure stays in `ambient.w`. For unit diffuse albedo and a clear upper hemisphere the latter is the outgoing Lambertian radiance. Keep the beam separate to avoid counting the Sun twice.

`Irradiance::build` evaluates

    E_sky / π = 2 ∫₀¹ μ ⟨L(μ,φ)⟩φ dμ.

Eight elevation rings share their chord geometry across all 40 solar elevations. The phase mean and its first cosine moment on each ring replace the repeated azimuth integral by one phase-weighted solar direction per volume sample. The local solar cosine is affine in cos φ. The approximation therefore integrates a linear incident field exactly for the phase used to select the sample. Green supplies a shared location for the three channels. The result uses 10 spatial bins, 32 azimuths for the precomputed phase and the existing 40 × 24 scattering coordinates. The CPU table occupies 15 KiB. Its ground row occupies three previously unused alpha rows in the in-scattering texture. No additional texture allocation or per-fragment lookup is needed on terrain.

`Receiver::create(gpu, sky)` reuses the second immutable descriptor set of the sky builder. The main sky always binds set zero. Call `receiver.draw(cmd, sky, frame, plane.level)` before sampling the mirror. The height is in metres. Call `receiver.invalidate()` when replacing the optical medium. The key contains altitude, solar elevation and step count. The lookup already accounts for horizontal solar azimuth. The receiver map needs no update for mere motion, bank, field-of-view changes or sun azimuth changes at fixed elevation.

`sky.comp` and `sky.glsl` store independent endpoints at the planet tangent. This avoids filtering the opposite boundary condition into a near-horizontal ray. Ground rays use the normalized distance to their first intersection. Sky rays use squared elevation above the limb. Signed square-root coordinates concentrate path samples around closest approach even on a chord with two monotone legs. The second derivative of an exponential density on the curved chord corrects each midpoint. At twilight the step count rises continuously from 20 to 36 and the coordinate stretches around the tangent. The source sample shifts by the first moment of extinction-weighted density.

The observer view is 96 × 96 RGBA16F (72 KiB) and the water view is 96 × 80 (60 KiB). Together they require 36 KiB more image payload than the earlier 128 × 96 view. This counts logical texels and excludes driver alignment and mip data for other passes. At fixed sun and mirror altitude, one sky update writes 72 KiB and takes 184,320 integration samples during daylight. The earlier map wrote 96 KiB and took 393,216 samples. Both LUTs are fully GPU-resident.

## Solar energy and limb

The angular radius 0.00465 radians is the rounded apparent radius at one astronomical unit. See [NASA, solar parameters](https://ntrs.nasa.gov/api/citations/19690023088/downloads/19690023088.pdf). For a uniform projected disc the normalized vertical coordinate z has density 2√(1−z²)/π. Two nodes at ±0.5 match the first two moments when fully visible. `finiteSun` integrates the visible interval in arcsine coordinates with eight Gauss nodes at partial occultation. The GPU scattering routine uses the area, centroid and variance of the visible circular segment. The finite source is progressively approximated as a point away from the fast-changing low-altitude transmittance field.

`solarDisc(ray, sun, lens, halfPixel, limb)` projects the four pixel corners onto the unit solar tangent plane. Each edge contributes triangle area inside the circle and circular sector area outside it. This integrates cos θ dΩ and handles bank and lens foreshortening. The computation runs only near the disc boundary. The original three-argument overload uses an analytically normalized radial approximation when no camera basis is available. The separate 0.9% halo retains the previous inverse-square distribution. The energy test covers the disc alone and excludes the halo. A uniform disc omits [wavelength-dependent solar limb darkening](https://acp.copernicus.org/articles/20/1961/2020/index.html), atmospheric refraction and any subpixel terrain occlusion at the surface. The image of a partially set Sun relies on geometry coverage and the integrated beam. It still assumes constant brightness over the visible segment.

`skydisc` compares the beam to 96 equal-area rings × 192 angles at six heights and 125 solar positions. Peak absolute three-channel beam error falls from 0.05601 to 0.000214 in the original clear profile and from 0.009701 to 0.000242 in the aerosol experiment. Peak geometric fraction error is 0.00084. `skydiscgpu` varies the pixel lattice over 9 × 9 subpixel offsets and three screen locations at 180–2160 lines. The packed-half column uses explicit half encoding followed by manual bit decoding to prevent compiler elimination. It is a quantization test, without the post-processing pipeline.

| 1080 lines, 243 offsets | Previous RMS | Projected FP32 RMS | Projected half RMS |
|---|---:|---:|---:|
| RTX 4060, 60° vertical | 0.4785% | 0.0001% | 0.0071% |
| RTX 4060, 95° vertical | 1.3741% | 0.0001% | 0.0058% |
| Radeon 780M, 60° vertical | 0.4785% | 0.0009% | 0.0153% |
| Radeon 780M, 95° vertical | 1.3741% | 0.0003% | 0.0187% |

## Transport checks

The numerical oracle changes only the specified component. These first tests use the original 680/550/440 nm sampling, preserving comparability with the earlier build.

- `airtest` splits atmospheric chords at the ozone layer boundaries and uses ten-point Gauss quadrature on each smooth interval. Its independent direct and isotropic tables match the engine to peak RGB-vector errors of 5.96 × 10⁻⁸ and 1.16 × 10⁻¹⁰. The analytic vertical-column check is below 4 × 10⁻¹⁵. Solar interpolation at the production 128² resolution has a 0.00407 peak absolute error on the sample grid. A 512² control reaches 0.00035.
- `skycheck` compares the production irradiance table to direct angular quadrature (36 elevations × 48 azimuths × 64 path steps) at 24 observer positions. The RMS relative error is 0.826% and the peak is 1.707%. A typical CPU build took 2.3–3.6 ms on the Ryzen 7 7840HS. Sky lighting adds two CPU table queries for the ordinary daylight beam and one for the ambient term. There are no frame-time heap allocations in this code.
- At Olden, 985.8 m altitude with 51° Sun, the spherical source J was (29.43, 34.32, 44.89) × 10⁻³. Angular integration gives E/π = (8.38, 17.10, 37.40) × 10⁻³ and the fast table gives (8.26, 16.91, 37.00) × 10⁻³. Substituting J for E/π overstates diffuse horizontal luminance by 1.03 stops there and 2.77 stops at 12 km for the same solar altitude.
- `skyref` performs independent backward path tracing. It uses four shell majorants, null collisions, explicit solar connections, exact Rayleigh and Cornette–Shanks sampling, Lambertian ground albedo 0.18 and Russian roulette. See [PBRT on transmittance](https://pbr-book.org/4ed/Volume_Scattering/Transmittance) and [volume scattering integrators](https://pbr-book.org/4ed/Light_Transport_II_Volume_Rendering/Volume_Scattering_Integrators). The control uses 262,144 paths per wavelength per case. Directional radiance replaces the noisy first order with a deterministic 8,192-step integral using the 512² solar map. The largest first-order discrepancy before replacement is 2.40 standard errors in the clear atmosphere and 2.23 in the aerosol scenario.
- At the same Olden eye, the path-traced E/π is (8.35, 17.04, 37.98) × 10⁻³. At a reflection 10.28° above the water and 10.21° from the Sun in azimuth, the fast sky model gives (28.09, 51.87, 89.88) × 10⁻³ against path-traced (28.21, 52.86, 93.45) × 10⁻³. The difference is 0.029 stops of luminance. At the opposite twilight sky the discrepancy reaches 0.164 stops in clear air and 0.211 in the aerosol scenario. Hillaire's isotropic closure still misses some directional high-order scattering. Reported sampling uncertainties exclude atmospheric model error. This lab has no independent polarized or refractive reference such as [libRadtran MYSTIC](https://libradtran.org/doku.php?id=basic_usage).

### Local terrain experiment

`skylocal` consumes measured first-hit terrain maps and solar glint strengths from the [haze lab](../haze/). Eight midpoint positions per sightline each see 128 azimuths × 256 uniform cosine bins. Rays stop at the measured surface, with a separate unscattered surface contribution. Later air bounces retain the global spherical ground model. In the first Olden data set, terrain occupies roughly 62% of the sphere. The secondary term toward the shaded crowns drops from the unoccluded (0.75, 1.56, 4.38) × 10⁻³ to (0.204, 0.732, 2.244) × 10⁻³ with terrain and the measured reflected beam. Using distant albedo 0.075 gives (0.193, 0.692, 2.068) × 10⁻³. This is a sensitivity test. Later bounces ignore local geometry, the terrain radiances depend on material revisions and the probe locations differ slightly from the unoccluded rays.

## GPU measurements

The Vulkan test builds the old and new maps, then reads them through their actual linear samplers. A double-precision CPU reference uses a uniform 1,024-step chord, an independent angular integration for the planet surface and finite solar disc quadrature. The Earth model, solar transmittance and isotropic multiple-scattering tables remain common to isolate map and sampling errors. The test visits 20,520 directions across 56 combinations of height and solar angle, including both sides of the limb, nearly vertical rays and twilight. The height range is 1 cm through 75 km. The earlier sky is the archived algorithm in `legacy.comp` and `legacy.glsl`. It also served as the old mirror source.

NRMSE is 100 × √(Σ‖error‖² / Σ‖reference‖²). Per-direction relative errors instead use a 10⁻⁴ norm floor. Water rows reuse upward rays with a different observer, so they overlap other groups. Day and low sun here split at sin(elevation) = 0.05. Camera and water maps are 96 × 96 and 96 × 80. The old map is 128 × 96 × 32 uniform-count samples.

| Group | Rays | Old NRMSE | RTX 4060 NRMSE | Radeon 780M NRMSE | RTX 4060 relative p99 |
|---|---:|---:|---:|---:|---:|
| Day sky | 6,120 | 0.308% | 0.206% | 0.205% | 0.667% |
| Low sun | 4,284 | 0.532% | 0.311% | 0.311% | 1.221% |
| Distant surface | 2,637 | 0.908% | 0.079% | 0.075% | 1.812% |
| Within 0.02° of limb | 2,349 | 14.162% | 0.301% | 0.302% | 1.936% |
| Above 12 km | 5,130 | 2.960% | 0.999% | 0.999% | 3.223% |
| Water origin | 8,991 | 39.359% | 0.213% | 0.212% | 0.941% |
| Olden water subset | 18 | 8.063% | 0.080% | 0.080% | 0.124% |

The early 20-step split map still had a 30.26% peak error in a dim, antisolar twilight direction. Finite-source integration, adaptive sampling and the centroid shift reduced this to 6.01%. The final maximum above 12 km is 6.64%. These figures quantify map discretization within the prescribed medium. They cannot bound the physical radiance error of that medium.

Vulkan stage timestamps in microseconds on the shared Linux workstation, 120 warm frames followed by 720 timed frames on the GeForce RTX 4060 Laptop GPU and 240 timed frames on the Radeon 780M. The daylight benchmark cycles stage order and varies sun and altitude. Each receiver measurement forces a cache miss. Typical flight reuses that pass when its key is unchanged. The reported medians and tails depend on clocks, thermal state, other desktop work and driver behavior.

| Stage | RTX p50 | p95 | p99 | Radeon p50 | p95 | p99 |
|---|---:|---:|---:|---:|---:|---:|
| Old sky | 21.54 | 23.46 | 23.84 | 90.81 | 95.06 | 95.30 |
| New sky | 14.34 | 16.16 | 16.51 | 55.15 | 58.95 | 59.47 |
| Receiver rebuild | 13.76 | 15.55 | 15.78 | 48.41 | 52.42 | 52.66 |

The adaptive twilight pass is more expensive. In a separate 480-frame 4060 sweep over −3° to +3°, the sky took 30.08/39.62/359.14 μs and forced receiver rebuilds took 28.74/38.18/1519.07 μs at p50/p95/p99. The older 32-step sky in this same run took 17.57/20.26/249.50 μs. This run had large outliers across all three passes. The daylight speedup does not extend to near-horizon Sun positions.

For the solar image, a separate 1080p compute-only sweep on the 4060 measured p50/p95/p99 of 32.54/34.69/39.20 μs for the old radial disc and 35.01/36.96/83.65 μs for projected overlap. The full land pass was also measured in matched ABBA pairs, 168 pairs per elevation. The paired median difference was +0.42 μs at −12°, +2.05 μs at +25° and +3.07 μs at +50°. The ground-facing test has large timing noise. The paired p95 deltas were +275, +138 and +4.1 μs respectively. This is insufficient to establish a sub-microsecond cost on the ground-facing views. Validation-layer runs were separate from timing.

## Spectral experiment for a later version

The active renderer retains the original atmospheric wavelengths. The optimized spectral conversion is staged privately for v0.2. The following measurements concern the prototype.

The historical profile uses the [three sample wavelengths from Bruneton's implementation](https://raw.githubusercontent.com/ebruneton/precomputed_atmospheric_scattering/master/atmosphere/model.h), with a nominal tint on each sample. Direct interpretation as RGB can distort low-sun chromaticity. [Bruneton's luminance mode](https://ebruneton.github.io/precomputed_atmospheric_scattering/index.html) integrates several wavelength batches. [García Liñán's optimized quadrature](https://fgarlin.com/blog/spectral-sky/) selects samples for a runtime spectral solver. Here the quadrature is derived from optical columns independently of the observer positions and scenes. The target is the [CIE 1931 2° standard observer](https://cie.co.at/datatable/cie-1931-colour-matching-functions-2-degree-observer) at 1 nm intervals from 360 through 830 nm. The [solar spectrum and ozone cross sections](https://raw.githubusercontent.com/ebruneton/precomputed_atmospheric_scattering/master/atmosphere/demo/demo.cc) are linearly interpolated from 10 nm bins. The RGB transform is normalized to preserve the same exterior white as the game.

`quadrature.py` samples transmissions T = exp(−R·dR − O·dO − M·τ), with R the molecular coefficient, O ozone absorption and M the Ångström spectral dependence. It integrates T, RT, MT, R²T and RMT over a grid of independent columns. The first solve used purely relative error. A second solve normalizes each scattering family at zero column and divides each spectrum by its tristimulus norm raised to 0.75. Squaring the residual then gives the geometric mean of relative-error and photon-noise weights. This balances bright and dim paths. For each wavelength tuple the matrix solves a linear least-squares problem with a hard exterior-white constraint. Repeated discrete coordinate descent searches the wavelength grid, including a comparison with fixed 680/550/440 nm samples. This is a local numerical optimum for this observer and family of optical profiles. Neither the photographs nor the transport sweeps below participate in the solve.

`spectrum.py` independently traces the 471 bands at five altitudes, seven solar elevations, eight look elevations and seven azimuths. This evaluates the same analytic medium and isotropic closure, isolating spectral projection error. A 15-bin control uses equal-width midpoint samples, with normalization to the same white. For the table, daylight solar elevations are 7°, 30°, 51° and 88°. Twilight here includes −2°, 0.5° and 2°. The displayed values are unclipped linear tristimulus NRMSE. Actual display gamut and tone mapping are separate. The experiment keeps a spectrally neutral ground.

| Clear atmosphere | Day beam | Day E/π | Day sky | Twilight sky |
|---|---:|---:|---:|---:|
| Three raw samples at 680/550/440 nm | 6.46% | 3.32% | 9.45% | 53.43% |
| Three optimized samples at 619/540/447 nm | 0.82% | 0.53% | 0.98% | 2.75% |
| Three balanced samples at 614/538/446 nm | 0.41% | 0.40% | 0.56% | 1.61% |
| Add 580 nm to original samples, balanced | 0.54% | 0.38% | 0.76% | 2.42% |
| Four balanced samples at 633/570/516/442 nm | 0.08% | 0.22% | 0.17% | 0.99% |
| Six balanced samples | 0.01% | 0.02% | 0.02% | 0.08% |
| Fifteen equal bins | 0.19% | 0.30% | 0.28% | 0.81% |

With a spectrally varying aerosol, the three balanced bands reach 0.39%, 0.34%, 0.57% and 1.75% for the same columns of the table. At the Olden observer, the original three-sample beam is (934, 835, 711) × 10⁻³ against a projected (892, 834, 718) × 10⁻³. The corresponding sky E/π is (8.26, 16.91, 37.00) against (9.40, 17.34, 36.29) × 10⁻³. At the water surface the far reflection sky is (28.09, 51.86, 89.88) against (31.51, 53.59, 89.50) × 10⁻³. These differences are too small to explain all the measured pixel discrepancies.

The 614/538/446 nm candidate maintains the three transport channels and all texture layouts. It adds one matrix-vector product when converting each final spectral sum to linear light. The solar white is already in that matrix. The sky radiance, direct beam, diffuse irradiance and cloud terms use it once. Transmission of a white surface uses the projected transmittance divided by solar white and clamped to [0,1]. It remains an approximation for colored surface spectra. Projection to nonnegative RGB discards small out-of-gamut channels.

The sky sweeps above helped choose the relative weighting. A further validation in `holdout.py` uses entirely different heights, directions, solar angles and aerosols. The thin profile uses τ₅₀₀ = 0.018, α = 0.85 and a 1.35 km scale. The hazier profile uses τ₅₀₀ = 0.085, α = 1.45 and 2.5 km. The held-out day and twilight sky NRMSE falls from 8.65% and 40.63% to 0.61% and 1.46% in the thin profile and from 10.07% and 41.70% to 0.63% and 1.50% in the hazier profile. The haze lab's 935 independent Olden paths also show a clear-air first-scatter error of 3.40% → 0.37% and neutral transmission error of 0.321% → 0.044%. These tests address spectral reduction within the atmospheric model. The real exposure, camera sensitivities, material spectra, atmospheric profile and lens response remain unknown.

## Aerosol sensitivity

The clear medium has a vertical, spectrally neutral aerosol optical depth of 0.004440 × 1.2 = 0.005328. The extra low layer in the initial mist shader adds 0.011 × 0.38 = 0.00418 only to finite ground paths. The sensitivity test uses optical depth 0.05 at 500 nm, Ångström exponent 1.2, a 2 km scale height, 0.95 single-scattering albedo and a Cornette–Shanks shape parameter 0.6. A second run raises the 500 nm optical depth to 0.085. The choices explore a plausible range, without estimating the actual air on the dates of the photos. See [Scandinavian aerosol observations](https://www.sciencedirect.com/science/article/pii/S1352231011010818), [subarctic photometry](https://www.sciencedirect.com/science/article/abs/pii/S0169809511004133), [Birkenes monitoring](https://www.miljodirektoratet.no/globalassets/publikasjoner/m142/m142.pdf) and [recent aerosol optical-depth records](https://acp.copernicus.org/articles/26/1809/2026/). [Lidar measurements of elevated aerosol layers](https://acp.copernicus.org/articles/18/13075/2018/acp-18-13075-2018.html) illustrate why one exponential is only a simplified scenario.

At Olden pixel (610,355), reflecting the original eye sky at the actual water level accounts for +0.140 stops before Fresnel and waves. The two aerosol scenarios bring the total difference to +0.66 and +0.90 stops respectively. They also change the entire direct beam, shade and attenuation over land. The measured sky is already too bright in the initial comparison below. No global boost or regional aerosol adjustment follows from this experiment.

## Matched photograph checks

`skyab` renders four matched cases in the current engine. These comparisons used the original atmospheric wavelengths at fixed exposure 12, with temporal jitter off and the original local photos unchanged. Only two things vary, independently. The ambient term is either spherical J or E/π. Reflection samples either use the eye map with its matching limb or the map at the dominant water altitude with that limb. Each pair uses the same scene state and medium. The engine class mask is eroded by four pixels to limit silhouette contamination. The table shows mean encoded RGB on a 0–255 scale. MAE averages absolute per-channel pixel errors. Exposure, tone response, sun, clouds and remaining terrain registration errors limit conclusions from these numbers.

| Region | Pixels | Photo | J and eye | E/π and receiver | MAE before → after |
|---|---:|---|---|---|---:|
| Olden sky | 149,429 | 166, 196, 223 | 181, 209, 241 | 181, 209, 241 | 15.34 → 15.34 |
| Olden shaded crowns | 10,904 | 41, 59, 63 | 41, 53, 66 | 39, 51, 65 | 12.44 → 12.58 |
| Olden pasture | 44,853 | 75, 79, 37 | 87, 91, 77 | 83, 87, 75 | 29.16 → 27.76 |
| Olden near water | 54,532 | 17, 138, 146 | 59, 146, 165 | 61, 144, 165 | 23.82 → 23.53 |
| Olden far reflection | 10,800 | 109, 172, 187 | 100, 164, 195 | 101, 163, 195 | 18.42 → 16.76 |
| Vatn land | 626,015 | 102, 114, 121 | 69, 74, 75 | 64, 69, 72 | 57.19 → 59.92 |
| Vatn water | 260,827 | 44, 97, 138 | 15, 47, 72 | 14, 43, 68 | 49.85 → 52.41 |

With the updated E/π but the eye map still bound, Olden far water averaged 98, 161, 194. The receiver raises the red and green channels of that patch while the hemispheric flux correction lowers them. Vatn is darker across land and water at this fixed exposure. The Olden near-water red excess and Vatn's large frame-wide deficit remain unresolved by sky transport. Isolating camera response, water body color and cloud shadow is necessary before inferring additional atmospheric correction.

## Reproduction

From the repository root, use a separate lab build. The examples below use the shared workstation scheduler. On a standalone machine omit the `.cache/reserved` wrapper and `FLY_JOB` settings. Keep the workstation wrapper for builds, benchmarks and validation while the shared job is active. The CPU regression also runs as part of `make check` via [the add-on](../../addons/skycheck.mk).

```bash
mkdir -p .cache/skycheck/repro
B=build-skycheck
R=.cache/skycheck/repro
.cache/reserved make -s -j2 -f Makefile -f research/skycheck/lab.mk BUILD="$B" \
    "$B"/{skycheck,airtest,skycases,skyflux,skyref,skylocal,skygpu,skyerrors} \
    "$B"/{skydisc,skydiscgpu,skycost,skyab,skyspectral}
for name in skycheck airtest skycases skyflux skydisc; do
    .cache/reserved taskset -c 14 "$B/$name"
done
.cache/reserved tools/validate "$B/skygpu" "$R/check.bin" 20 96 96 0
.cache/reserved "$B/skygpu" "$R/day.bin" 20 96 96 720
.cache/reserved "$B/skygpu" "$R/dusk.bin" 20 96 96 480 twilight
FLY_GPU=780M .cache/reserved "$B/skygpu" "$R/amd.bin" 20 96 96 240
env FLY_JOB=cpu .cache/reserved "$B/skyerrors" --flux --finite "$R/day.bin" "$R/amd.bin"
.cache/reserved "$B/skydiscgpu" 720
.cache/reserved "$B/skycost" 168
```

The first six Monte Carlo runs are independent of imagery. `skylocal` consumes the haze lab's `sites.csv` and `sites.f32` and accepts a path prefix followed by replicate count and distant ground albedo. The matched render requires the terrain assets. Only the photograph comparison needs the local attachments.

```bash
for profile in clear coastal; do
    for group in angular flux aerial; do
        env FLY_JOB=cpu .cache/reserved "$B/skyref" "$profile" "$group" 262144 > "$R/$profile.$group.csv"
    done
done
python3 research/skycheck/report.py "$R"/*.csv
env FLY_JOB=cpu .cache/reserved "$B/skylocal" .cache/haze/sites 4 .18
for site in olden vatn; do
    .cache/reserved "$B/skyab" "$site" "$R/$site"
done
env FLY_JOB=cpu .cache/reserved python3 research/skycheck/measure.py "$R"
```

For the optional spectral checks, use the public data inputs expected by [the haze lab spectral reader](../haze/spectral.py), NumPy and Python. The matched photograph measurement additionally requires Pillow and SciPy. The scripts cache numeric radiance arrays in the supplied directory, so choose a fresh directory after changing inputs or transport. Only the public numerical data is downloaded.

```bash
mkdir -p .cache/haze
curl --fail --location https://files.cie.co.at/Publications-datasets/CIE_xyz_1931_2deg.csv \
    --output .cache/haze/observer.csv
curl --fail --location https://raw.githubusercontent.com/ebruneton/precomputed_atmospheric_scattering/master/atmosphere/demo/demo.cc \
    --output .cache/haze/irradiance.txt
env FLY_JOB=cpu .cache/reserved python3 research/skycheck/spectrum.py "$B/skyspectral" "$R"
env FLY_JOB=cpu .cache/reserved python3 research/skycheck/quadrature.py "$R" --relative
env FLY_JOB=cpu .cache/reserved python3 research/skycheck/quadrature.py "$R"
env FLY_JOB=cpu .cache/reserved python3 research/skycheck/holdout.py "$B/skyspectral" "$R"
```

CIE 2019, *Colour-matching functions of CIE 1931 standard colorimetric observer*, International Commission on Illumination, Vienna, AT, [DOI 10.25039/CIE.DS.xvudnb9b](https://doi.org/10.25039/CIE.DS.xvudnb9b). The Bruneton demonstration source carries its copyright and license in the linked file. Neither external table ships in the game.
