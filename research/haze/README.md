# Finite air paths over mountains and water

The [terrain air update](terrain-air.md) revisits these experiments on
the current landscape and separates emitted camera codes from the
finite path integral. It documents the field now used in flight.

This is an opt-in radiometry lab. The game build does not depend on these files. All measurements use Vulkan renders and numerical transport. Reference photographs are read only for native-pixel comparisons. No photo pixel is an input to a shader, lookup table or model parameter. Terrain and derived measurements use © Kartverket under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See [asset provenance](../../assets/SOURCES.md).

## What sets the dark limit

At a diffuse black receiver, the camera still measures light scattered into the finite sightline. The direct contribution depends on visibility **along the path**. A ground shadow only describes its last point. The secondary contribution depends on how much of the bright sky a scattering point can see and on the radiance of the surfaces replacing that sky.

The initial Olden audit sampled one pixel in every 4 × 4 square at the registered 1280 × 786 pose, with clear weather and the sun at heading 193°, elevation 51°. The initial camera curve used gain 12, per-channel Reinhard and sRGB. Engine output evolved during this audit. The display numbers below describe that first snapshot and are included to identify the original discrepancy. Comparisons between newer models use linear radiance divided by extraterrestrial solar irradiance.

| Original Olden aperture | Range km | Sunlit air | Photo RGB | Original render RGB | Black receiver RGB | Black, shared sky profile RGB |
| --- | ---: | ---: | --- | --- | --- | --- |
| Shadowed crowns #1 | 2.862 | 99.96% | 41, 60, 63 | 67, 87, 93 | 43, 59, 85 | 39, 56, 83 |
| Near water #4 | 2.587 | 100% | 19, 137, 146 | 12, 133, 138 | 41, 57, 81 | 36, 53, 79 |
| Water around row 640 | 2.110 | 100% | 2, 124, 130 | 0, 131, 133 | 37, 51, 74 | 32, 48, 72 |

The crowns' terrain visibility averaged 87.5%. The label of the aperture does not imply a fully shadowed receiver. A spectral water column converted to linear sRGB can contribute signed red. This limits the black-receiver argument to surfaces with nonnegative RGB.

| Field aperture, origin and size in pixels | Photo B | Original render B | Black B | Black B with shared sky | Only molecular direct B, 471 wavelengths |
| --- | ---: | ---: | ---: | ---: | ---: |
| 323,682 · 55 × 30 | 24.5 | 99.9 | 70.4 | 68.7 | 46.9 |
| 296,624 · 34 × 15 | 32.8 | 100.5 | 74.6 | 72.5 | 50.0 |

Both field paths were fully sunlit. Their ranges averaged 1.935 and 2.169 km. Removing every aerosol and every secondary collision still leaves a substantial blue signal under that lens model. A darker surface alone cannot explain this observation. JPEG exposure, colour adaptation, polarization, time of day and atmospheric state are unknown. Any equivalent linear value inferred through a virtual camera is conditional on that camera.

## Numerical isolation

[Hillaire 2020](https://onlinelibrary.wiley.com/doi/full/10.1111/cgf.14050) motivates small atmosphere tables and an isotropic closure for multiple scattering. [Bruneton's reference equations](https://ebruneton.github.io/precomputed_atmospheric_scattering/atmosphere/functions.glsl) motivate finite-path transmittance and the separation between scattering and irradiance. The integral used in `paths.comp` is

```
T(s) = exp(−∫[0,s] σₑ(t) dt)
L = T(D) L_surface
  + ∫[0,D] T(s) [V(s) E_sun(s) (βᵣ Pᵣ + βₘ Pₘ) + (βᵣ + βₘ) J(s)] ds
```

All path distances and coefficients use km and inverse km. Each interval uses a constant midpoint source with the analytic Beer weight and a near-zero expansion. Altitude is the exact radius of the chord point minus the planet radius. The shader reads the renderer's direct beam, multiple scattering, occlusion and cloud tables to isolate their **application**. It records both air profiles and separates the three direct components and the secondary term. Sky rays, shore-extended mirror texels and terrain beyond the start of the renderer's far blend are excluded. Object depth and composited clouds can change the endpoint reconstruction in newer builds. The complete-frame test below includes the actual composition.

At Olden, 52,909 finite paths gave RMS convergence differences of 1.67 × 10⁻⁶ radiance and 0.00059 percentage points of transmittance between 256 and 1024 steps. Using the original medium, the production volume's RMS display error was 0.338 codes, p99 1.19. Most of the floor therefore originates in the incident-light model and response, well before any residual quadrature error.

The original clear sky used Rayleigh coefficients (0.005802, 0.013558, 0.033100) at scale height 8 km. Aerosol extinction was 0.004440 at scale 1.2 km with single-scattering albedo 0.9 and Cornette–Shanks parameter 0.8. The original ground volume added 0.011 at scale 0.38 km with single-scattering albedo 0.95. Thus the zenith aerosol optical depths were 0.005328 and 0.009508 respectively. The local layer was absent from incident sunlight, the sky and most reflections. A shared profile is a consistency experiment. A real inversion or coastal layer would require consistent illumination through that layer as well.

### Independent wavelength check

`spectral.py` samples 360–830 nm at 1 nm, interpolates the 10 nm solar spectrum and ozone cross sections in [Bruneton's demo](https://ebruneton.github.io/precomputed_atmospheric_scattering/atmosphere/demo/demo.cc.html), and integrates against the [CIE 1931 two-degree observer](https://cie.co.at/datatable/cie-1931-colour-matching-functions-2-degree-observer). The reference uses 300 DU, exponential molecular density, 96 km upper boundary and a diagonal adaptation to the engine's incident RGB. Gauss–Legendre integration splits the solar column at the ozone knots. Doubling 20 nodes to 40 changed the largest result by 2.91 × 10⁻¹⁶. This validates quadrature convergence for these high-sun paths. The original three-band direct red was about 12–13% lower than the spectral reference on the fields. Blue agreed within 2%.

An alternate aerosol with AOD at 500 nm of 0.05, Ångström exponent 1.2, 2 km scale height, albedo 0.95 and phase parameter 0.6 raised the fields' direct-only blue to 51.1 and 54.8 display codes. [Polar-AOD measurements](https://acp.copernicus.org/articles/26/1809/2026/acp-26-1809-2026.html) and [coastal measurements at Andenes](https://epic.awi.de/24682/1/Toledano-etal-AE.pdf) motivate the sensitivity range. They cannot establish the atmosphere over this particular valley. [Schneegans et al. 2024](https://onlinelibrary.wiley.com/doi/10.1111/cgf.15010) show how particle distributions and refractive indices enter a more detailed Mie model. There is no measured contemporaneous particle distribution here.

`finitequad.py` compares the original samples with two [skycheck quadratures](../skycheck/quadrature.py) fitted to optical columns. Every 53rd finite path with visibility above .999 was retained. These 935 Olden rays, mean range 3.382 km, were independent of the fit. Both camera and solar integrals used 16 Gauss nodes per interval. Direct scattered radiance is projected to linear RGB once, and transmission of a neutral surface is divided by projected exterior white. Relative errors are Euclidean norms over paths and channels divided by the corresponding 471-band norm.

| Wavelengths, nm | Clear direct | Clear transmission | Coastal direct | Coastal transmission |
| --- | ---: | ---: | ---: | ---: |
| 680, 550, 440 | 3.401% | .321% | 2.513% | .503% |
| 619, 540, 447 | .339% | .048% | .326% | .056% |
| 614, 538, 446 | .366% | .044% | .190% | .058% |

These are high-sun tests of direct scattering and neutral transmission. They do not measure multiple scattering, camera gamut mapping or the spectra of coloured surfaces. Changing the wavelengths would require updating sky, sunlight, incident diffuse light and aerial perspective together.

### Terrain and secondary scattering

[Three-dimensional DART transport](https://www.sciencedirect.com/science/article/pii/S0034425723004984) and [Wang et al. 2024](https://www.sciencedirect.com/science/article/pii/S0924271624002843) identify surrounding terrain as a radiometric boundary. Here the quantity of interest is the spherical incident radiance **at each airborne scattering point**. It is distinct from cosine-weighted irradiance on a horizontal patch.

1. `local.comp` sweeps azimuths through the actual height field around each path midpoint. The running maximum of sin(elevation) gives the newly visible solid angle. This avoids counting slopes hidden by a nearer ridge. Each exposed interval samples the landscape or water shader from the scattering point. Unit direct and diffuse passes are combined with the local beam and sky irradiance divided by π. The reflected solar delta of a smooth plane is stored separately.
2. `local.cpp` uses the independently checked linear split of the [skycheck closure](../skycheck/medium.hpp). It replaces the distant ground term, subtracts displaced clear-air radiance and removes the corresponding feedback gain. A negative equivalent albedo can occur when mountains obscure enough blue horizon. Such an equivalent is a diagnostic only, never a material value.
3. `angular.cpp` takes the exported directions and solves the forward integral without that subtraction. It uses numerical sky and finite surface rays, exact first-scattering phase, then the global multiple-scattering table beyond the local boundary. It reports the directional phase convolution, the isotropic mean and a one-step approximation for the short incoming air paths.
4. [skycheck's independent Monte Carlo solver](../skycheck/local.cpp) samples subsequent collisions and a distant spherical ground. Local visibility and actual surface radiance enter on the first incoming sightline. Both numerical methods share that boundary. Neither traces local terrain at every later bounce. Incoming air rays neglect local shadow volumes, an important limitation near sunset. No cloud layer is present in these reference tests.

The Olden directional export uses 8 gas midpoints, 128 azimuths and 256 equal sin(elevation) bins, with a radial interval at most 5 m to 16 km. About 62% of directions encounter terrain. Less than 0.03% of the sphere was an untraced ground direction there. For reproducibility the table shows the 12:34 UTC snapshot with the new botanical landscape. All entries are **blue radiance ×1000**. The first three measurements use a single central ray per aperture, so they differ slightly from the aperture means above.

| Path | Global secondary at ρ=.18 | Local isotropic closure | Directional deterministic, distant ρ=.075 | Monte Carlo at same ρ | Monte Carlo standard error | Direct + Monte Carlo |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Crowns (446,446) | 3.979 | 1.748 | 1.977 | 1.996 | .0018 | 6.020 |
| Field (350,697) | 2.741 | 1.133 | 1.272 | 1.281 | .0032 | 3.750 |
| Pasture (313,631) | 3.059 | 1.262 | 1.407 | 1.416 | .0041 | 4.210 |

Monte Carlo used four replicates per band and path. The deterministic calculation at 24 steps differed by under 1% in blue and changed by at most 0.0021 in these units at 48 steps. At distant ρ=.18 its secondary blue estimates were 2.121, 1.363 and 1.512. The larger effect is from replacing the local boundary and obscured sky. The alternative ρ=.075 brackets darker distant terrain. Its use is confined to this sensitivity check. The spherical mean without directional convolution gave 1.990, 1.314 and 1.464 at distant ρ=.075. Replacing the lower air integral by one midpoint then changed those values by less than 0.0001.

### Polarization sensitivity

[Schechner et al.](https://cave.cs.columbia.edu/Statics/publications/pdfs/Schechner_AO03.pdf) discuss partial polarization of airlight. The [single-scatter Rayleigh model](https://www.mdpi.com/2072-4292/14/9/2193) gives an ideal degree (1 − cos² θ)/(1 + cos² θ). In `polar.py` only the molecular direct term is polarized. Compensation restores the exposure of unpolarized light. At actual phase angles 84.98° and 81.75°, an ideal camera-up polarizer would take the fields' B ×1000 from 3.74 and 4.20 to 1.64 and 1.92. It also takes crowns from 6.00 to 3.22, and a smooth water reflection of unpolarized sky at (625,640) to 11.6% of its former intensity. This intentionally idealized sensitivity test cannot infer filter use from the JPEG. It also shows why changing only haze would be an inconsistent optical model.

## GPU candidates

### Terrain-dependent incident light

`source.hpp` implements a world-space field of incoming diffuse radiance for clear air. Each layer represents a scattering altitude. [Stadlbauer et al. 2025](https://onlinelibrary.wiley.com/doi/10.1111/cgf.70051) explore multi-view radiance caching in heterogeneous volumes. Here a small fixed grid is possible because the mountain boundary is static, and the directly shadowed beam remains a live per-ray evaluation.

* `surface.comp` samples the existing landscape and water models in world coordinates with local direct and diffuse irradiance. This is a coarse nadir radiance approximation for land. Water uses two outgoing quadrature angles and redistributes the ideal plane's solar reflection over the upper hemisphere. Only the terrain shadow is baked into this clear-sky field.
* [air_sectors.comp](../../shaders/air_sectors.comp) tabulates the sky integral above each possible skyline. Four azimuths per sector, 16 sin(elevation) intervals concentrated at the tangent and 16 path-length intervals integrate direct phase and the existing distant multiple-scattering model. The convention includes 1/2 for the spherical mean and excludes the sun disc.
* `source.comp` accumulates a radial viewshed at every node of the 3D world grid. Radii increase as the cube of the sample coordinate out to 16 km. An interval's median sin(elevation) is inverted on the sampled terrain segment. Beer attenuation and short-path scattering are applied before adding the visible sky integral. At unresolved distant boundaries a spherical sea approximation closes the integral. The outer grid samples and top layer use the global closure.
* `field.glsl` samples the resulting incident radiance in the view volume. The direct beam and its terrain and cloud visibility are still evaluated on every camera path. The field only supplies the secondary source. Rebuild when terrain, profile or the sun direction changes. A moving or tilted camera can reuse the same data. The test implementation retains its intermediate textures for repeated measurements.

The middle configuration uses a 256² RGBA16f surface, 64² × 9 RGBA16f field and 17 × 9 × 8 RGBA16f sky integral. These occupy 524,288, 294,912 and 9,792 bytes, respectively. The diagnostic uploads two additional 40 × 24 RGBA32f maps of 15,360 bytes each to isolate the distant albedo from terrain illumination. The normal global-albedo scenario can reuse the existing atmospheric source. The 64² horizontal resolution is for one approximately 41 km survey. Preserving that footprint over several tiles needs proportional resolution or a local cache.

The main approximations are finite terrain resolution, missed narrow skyline peaks, nadir land radiance, assuming isotropic incidence at the last collision and a clear sky inside the secondary term. The directly shadowed sun alone cannot represent a changing overcast sky. Do not infer cloud radiance from the field. Higher layers converge to the global approximation.

### Cross-region test

Each condition below uses three distinct terrain or water rays. The extra Olden solar directions reuse its geometry. All five are clear-air computations with distant ρ=.18. The error is the relative RGB norm of the **secondary** term compared with the angular solver at 24 steps. The isotropic column uses the full angular map without phase weighting. The five GPU configurations are defined in `source.cpp`. Q0 uses a 32² × 7 grid and 8 directions with 11 radial intervals. Q1 is the middle configuration above. Q2 adds four surface samples per cell. Q3 doubles the surface resolution to 512², with 16 directions, 15 intervals and a single sample. Q4 uses a 128² × 12 grid, 16 directions, 20 intervals and four surface samples per cell.

| Survey and solar elevation / heading | Global | Isotropic | Q0 | Q1 | Q2 | Q3 | Q4 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Olden 51° / 193° | 100.17% | 2.62% | 16.43% | 11.50% | 10.99% | 9.17% | 8.25% |
| Vatn 49° / 245° | 39.07% | 4.08% | 16.89% | 13.88% | 20.36% | 15.55% | 13.14% |
| Tafjord 47° / 220° | 10.64% | 1.91% | 4.08% | 17.55% | 11.75% | 8.65% | 8.76% |
| Olden 9° / 178° | 43.89% | 2.95% | 13.83% | 11.03% | 11.31% | 9.21% | 7.04% |
| Olden 24° / 28° | 51.05% | 2.71% | 5.65% | 2.44% | 3.00% | 2.72% | 2.80% |
| All 15 | 36.88% | 2.25% | 7.79% | 16.15% | 11.97% | 8.99% | 8.73% |

The brightest path dominates the combined norm. At the snowy Tafjord ridge, reference secondary blue ×1000 is 7.946 and Q1 gives 9.308. Higher grid resolution did not consistently reduce error. This small test does not justify selecting Q0 as a general optimum.

On the RTX 4060 Laptop GPU, the Q1 rebuild took 214.1 / 231.7 / 232.4 µs for the surface, 10.2 / 11.1 / 11.3 for sky sectors and 104.3 / 107.6 / 108.0 for the source field. The packed camera pass took 30.1 / 35.8 / 35.8 µs with a global source and 32.4 / 37.9 / 37.9 with the field. These are p50 / p95 / p99 GPU timestamps over 32 paired runs after eight warmups.

### Single camera volume

`mistpack.comp` writes one 96 × 54 × 48 RGBA16f image. RGB stores integrated in-scattering and A stores the integrated density of the shared aerosol in equivalent sea-level km. `packed.glsl` reconstructs the molecular column over the viewing chord. It evaluates a series through the fourth power of the half-height change in scale lengths, shifted to the mean altitude of a parabolic chord. The uniform high-observer path integrates the ozone tent and uses an exponential secant for large changes. All scene endpoints in the tested cameras lie below 10 km. Additional high-altitude cloud layers would require a corresponding check on both endpoint heights. At distance coordinate p on a quadratic sample grid, integer j = floor(p), the interpolation weight is (p² − j²)/(2j + 1). This gives linear interpolation in physical distance, including between the origin and the first nonzero sample.

A camera column stops only when the **near edge** of the next interval lies below sea level throughout its interpolation footprint. The perspective ray before normalization has length at least one, so normalization has Lipschitz bound one on this camera plane. The maximum possible change in vertical direction within one volume texel is bounded by the diagonal of that texel in the unnormalized lens plane. The spherical altitude is at most h₀ + d μ + d²/(2R), by concavity of the square root. A negative upper bound beyond the 400 m guard and 2 m margin implies that every corresponding forward ray has already met the sea. The guard covers the displaced crest patch. This argument assumes visible endpoints are clipped by the first water or terrain intersection. A separate shader variant fills skipped texels with 16,000 to expose stale reads. Tests compare all resulting pixels, including sky and shoreline.

The two original images together occupy 3,981,312 bytes. One image occupies 1,990,656 bytes. Those are logical texel and full-write counts, excluding alignment, cache, tiling and compression. The packed reader needs one trilinear lookup per endpoint. Benchmarks still allocate both original images to permit switching pipelines. A normal integration could release the unused second image once all consumers use the packed reader.

`check.py` compares the centred-ray column reconstruction with independent 80-node quadrature. Its deterministic sample covers 128,987 valid paths and 196,608 lens footprints. Surface rays and horizon-near rays remain physically above the sphere. The largest observed normalized ray variation was 0.966 of the analytic footprint bound.

| Category | Valid paths | RMS ΔT in percentage points | p99 | Maximum |
| --- | ---: | ---: | ---: | ---: |
| Near | 32,461 | .000170 | .000820 | .002428 |
| Horizon | 30,990 | .001133 | .003608 | .005538 |
| Terrain | 32,768 | .003681 | .016311 | .032105 |
| Upper atmosphere | 32,768 | .005704 | .028843 | .081849 |

This check includes half-float column storage and distance interpolation. It isolates a centred ray and leaves angular interpolation and actual color responses to the Vulkan tests.

### Reflections

The original reflected terrain mixed a full sky color with the receiver using constant extinction. That imports light from beyond the finite endpoint and does not sample the actual shadows on the water-to-terrain path. `segment.glsl` begins at the ray's intersection with the reflecting plane and integrates to the terrain or cloud centroid. The part from the virtual eye to the plane contributes no gas. The planet-curvature term is evaluated along the ray. Both endpoints in the scene are below the ozone layer. The optical model still inherits the renderer's planar reflection geometry.

In the initial unweighted survey of reflected terrain before Fresnel, roughness filtering and camera-side propagation, four Beer segments reduced RMS display error against 256 independently integrated steps from 11.65 to 1.19 codes at Olden and 24.63 to 2.99 at the low observer. This deliberately includes reflected samples that contribute little or nothing to actual visible water. `frames.py` measures the complete water result.

The following complete-frame snapshot included the receiver-height sky, camera response, cloud views and finite paths to cloud centroids. The reference keeps identical terrain, water, camera volume, wave filtering and optics and uses 256 segments in the mirror. RMS is taken over all three output channels of water pixels identified by the engine's own surface mask.

| View | Original mirror RMS | Two steps RMS | Four steps RMS | Four steps maximum |
| --- | ---: | ---: | ---: | ---: |
| Olden | .757 | .054 | .054 | 1 |
| Vatn | .400 | .161 | .109 | 1 |
| Low sun, 220 m observer | 10.228 | .371 | .284 | 10 |
| Cloudy | 1.317 | .578 | .415 | 3 |
| Dusk | 2.643 | .042 | .025 | 1 |
| 9.4 km observer | 0 | 0 | 0 | 0 |
| Looking away from sun | .154 | .015 | .013 | 1 |

The high case had no changed reflection at the observed water pixels. At the same snapshot the packed camera volume differed from a two-volume shared profile by .099–.141 codes RMS and at most one code. Clipping and the poison sentinel also stayed within one code of the unpruned volume at every pixel. Comparisons use untouched engine PNGs and preserve each pose's native dimensions.

### GPU and CPU cost

RTX 4060 Laptop GPU on Vulkan. The 1920 × 1080 timing run uses density 168, manual exposure, no aircraft and no temporal jitter. Each mode receives the same moving camera and time, with recording order rotated over 24 warm-up and 96 measured frames per mode. GPU timestamps include the complete labelled stage. CPU time covers command preparation and submission after the previous in-flight fence has signaled. Timings are in microseconds, reported as median / p95 / p99. Shared-machine contention makes the tails unstable. These are isolated stage costs and paired observations. Presentation was disabled.

| Pose and mode | Mist | Land | Mirror | GPU total | CPU record and submit |
| --- | --- | --- | --- | --- | --- |
| Olden, original | 65.8 / 70.1 / 79.3 | 486 / 887 / 1735 | 108 / 124 / 358 | 836 / 1846 / 2228 | 76 / 281 / 484 |
| Olden, packed + two steps | 42.6 / 45.4 / 80.9 | 504 / 782 / 1410 | 124 / 334 / 1126 | 840 / 1751 / 2062 | 76 / 136 / 170 |
| Low, original | 59.1 / 62.7 / 71.2 | 409 / 660 / 1579 | 102 / 273 / 1111 | 719 / 1661 / 2108 | 103 / 222 / 262 |
| Low, packed + two steps | 49.6 / 54.3 / 256 | 427 / 1460 / 1766 | 113 / 125 / 1069 | 741 / 1937 / 2090 | 100 / 170 / 338 |
| Cloudy, original | 82.9 / 113 / 349 | 483 / 841 / 1697 | 110 / 118 / 327 | 1146 / 2363 / 2541 | 76 / 165 / 307 |
| Cloudy, packed + two steps | 61.4 / 67.0 / 316 | 500 / 778 / 1033 | 173 / 391 / 443 | 1228 / 2203 / 2388 | 71 / 146 / 225 |

These figures were captured before the final uniform high-altitude branch, buildings and shoreline rasterization. The camera volume writes less data and fills faster, while the land pass pays for analytic transmittance. At the earlier, lighter landscape snapshot the same two-step experiment had reduced median Olden GPU time from 758 to 731 µs. A complete-frame speedup therefore depends on shader composition. At cloudy pixels the finite integration to a reflected cloud centroid is costly. A later option amortizes that work in a separate camera volume anchored at the reflecting plane.

### Mirrored volume

The later sweep includes villages, shoreline geometry and a separate mirrored version of `mistpack.comp`. Each ray from the virtual camera advances to the reflecting plane before the first scattering sample. The 65 km quadratic distance grid starts there. The small variant uses 64 × 36 × 24 cells at 442,368 bytes and the large one 96 × 54 × 32 at 1,327,104 bytes. The two packed volumes together use 2,433,024 or 3,317,760 logical bytes. Both reflected terrain and cloud centroids access the same table. A ray that reaches its endpoint before crossing the plane has unit transmission and zero airlight in this model. Handling unsupported reflected geometry is a separate visibility problem.

The later snapshot gave the following water-pixel RMS against its 256-step reference, in display codes. All variants share the same packed main camera medium here. The original reflected path is the `clipped` mode. This isolates only the return leg. Water pixels are selected by the engine mask, including paths that cannot contribute a visible reflection.

| Scene | Water pixels | Original | Two steps | Four steps | Eight steps | Small | Large |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Olden | 104,792 | .934 | .065 | .066 | .059 | .266 | .192 |
| Low | 110,982 | 7.827 | .149 | .119 | .081 | .191 | .156 |
| Cloudy | 71,872 | 2.122 | .703 | .474 | .266 | .340 | .251 |

The small volume's maximum error was three codes and the large volume's was two. The packed camera volume differed from the two-volume shared profile by .168, .104 and .144 codes RMS. Across all three complete frames, the clipped variant and the poison sentinel stayed within one code of the unpruned output. The Olden captures passed Vulkan synchronization validation.

The final timing run used 64 paired frames per mode after 24 warmups with the same 1080p settings. Stage and total times in µs are p50 / p95 / p99. The nearby mode adds the clear-sky Q1 field to both paths, with the update performed once ahead of the sequence. The benchmark prepass relies on a constant sun direction and cloud cover during the flight. A changing light field would need explicit scheduling after shadow updates.

| Scene and mode | Mist | Mirror | Return fill | GPU total | CPU record and submit |
| --- | --- | --- | --- | --- | --- |
| Olden original | 58 / 61 / 61 | 103 / 105 / 106 | — | 841 / 994 / 1442 | 68 / 137 / 161 |
| Olden two steps | 40 / 41 / 41 | 118 / 121 / 122 | — | 838 / 1407 / 1991 | 67 / 99 / 119 |
| Olden small | 38 / 40 / 40 | 104 / 106 / 108 | 25 / 27 / 29 | 845 / 893 / 1287 | 71 / 133 / 144 |
| Olden large | 38 / 39 / 1068 | 103 / 108 / 1162 | 40 / 43 / 45 | 862 / 1926 / 2065 | 68 / 124 / 148 |
| Olden nearby | 41 / 42 / 42 | 103 / 106 / 108 | 28 / 30 / 31 | 851 / 1457 / 1966 | 75 / 126 / 147 |
| Cloudy original | 77 / 79 / 80 | 112 / 116 / 1119 | — | 1168 / 1358 / 2215 | 74 / 147 / 342 |
| Cloudy two steps | 58 / 60 / 61 | 167 / 171 / 173 | — | 1199 / 2033 / 2361 | 70 / 139 / 162 |
| Cloudy small | 54 / 57 / 58 | 112 / 118 / 124 | 36 / 38 / 42 | 1178 / 1383 / 2235 | 75 / 136 / 162 |
| Cloudy large | 53 / 54 / 55 | 112 / 115 / 115 | 59 / 61 / 63 | 1198 / 1326 / 2201 | 79 / 149 / 359 |

Two steps suit clear reflections in this sample. The small volume amortizes cloud visibility across the mirror and reduces the cloudy RMS by half compared with two steps. The small volume increased median full-frame GPU time by approximately 4 µs at Olden and 10 µs with clouds versus the original. These are small relative to the measured tail variability.

### Paired photograph check

The final Olden captures used the then-current camera response, manual gain 12 and static positions. These are mean absolute RGB differences in native display codes over **every** pixel of each rectangle, with no visibility or material mask. The first four areas correspond to [matching areas](../matching/areas.json) 1, 4, 5 and 9. The field and pasture are the two additional apertures above.

| Mode | Crowns | Near water | Far reflection | Valley | Field | Pasture |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Original | 12.58 | 24.45 | 17.59 | 19.77 | 29.46 | 17.49 |
| Shared profile | 12.83 | 23.36 | 17.54 | 20.27 | 28.22 | 17.14 |
| Packed + small return | 12.83 | 23.36 | 17.65 | 20.29 | 28.20 | 17.11 |
| Same + Q1 source | 15.56 | 21.01 | 19.64 | 25.03 | 24.30 | 15.72 |

A more accurate local secondary source improved the fields and near water but worsened the crowns and valley. Registration, surface radiance, weather and camera response all influence these comparisons. The controlled radiometry therefore supports another joint illumination and optics test. It gives no basis for a universal reduction of haze. The experimental passes remain isolated from the game build.

## Reproduction

Run from the project root. The private Makefile extension generates variant shader sources in the build tree. Its assertions intentionally flag a changed production call site. The profile tables used for the numerical comparisons above are the original 680/550/440 nm approximation. Re-run both baselines and all candidates after any atmosphere, scene or camera changes.

```sh
mkdir -p .cache/haze
.cache/reserved make -s -f Makefile -f research/haze/lab.mk BUILD=build-haze -j2 \
  build-haze/haze build-haze/haze-local \
  build-haze/haze-angular build-haze/haze-source
.cache/reserved tools/validate build-haze/haze olden .cache/haze/olden 4 256
.cache/reserved build-haze/haze olden .cache/haze/olden-1024 4 1024
env FLY_JOB=cpu .cache/reserved python3 -B research/haze/score.py --areas \
  --converge .cache/haze/olden-1024 .cache/haze/olden
env FLY_JOB=cpu .cache/reserved python3 -B research/haze/score.py --candidate --split .cache/haze/olden
env FLY_JOB=cpu .cache/reserved python3 -B research/haze/check.py
```

The optional wavelength calculation uses two small public inputs, fetched outside the compute queue. They are research inputs only.

```sh
curl -fsSL https://raw.githubusercontent.com/ebruneton/precomputed_atmospheric_scattering/master/atmosphere/demo/demo.cc \
  -o .cache/haze/irradiance.txt
curl -fsSL https://files.cie.co.at/Publications-datasets/CIE_xyz_1931_2deg.csv \
  -o .cache/haze/observer.csv
env FLY_JOB=cpu .cache/reserved python3 -B research/haze/spectral.py .cache/haze/olden.bin
env FLY_JOB=cpu .cache/reserved python3 -B research/haze/finitequad.py .cache/haze/olden.bin
```

Generate angular sites and compare the terrain-aware methods. The ordered arguments to `haze-local` are azimuths, gas samples, radial step in metres, background integration steps, optional export prefix, map, optional sun elevation and optional sun heading. The angular reference and independent Monte Carlo require exactly 128 azimuths and 8 gas samples. The directional file has sequential float32 tuples (distance in km, radiance RGB, direct visibility) in order [3 paths][8 samples][128 azimuths][256 sin(elevation) bins]. A negative distance indicates sky. Azimuth zero points toward the horizontal sun direction, then increases counterclockwise about the vertical. Bin j has sin(elevation) = 2(j + 0.5)/256 − 1. The accompanying CSV carries directions, altitude, solar geometry and the integrated mirror delta. Reported direct light in `haze-local` is unoccluded. The independent camera probe measures actual path visibility.

```sh
.cache/reserved tools/validate build-haze/haze-local 128 8 5 24 .cache/haze/day olden > .cache/haze/day.local
env FLY_JOB=cpu .cache/reserved build-haze/haze-angular .cache/haze/day .18 24 > .cache/haze/day.angular
.cache/reserved taskset -c 14 build-haze/haze-source .cache/haze/day.csv 32 .18 5 olden > .cache/haze/day.field
env FLY_JOB=cpu .cache/reserved python3 -B research/haze/fields.py .cache/haze/day
env FLY_JOB=cpu .cache/reserved build-haze/haze-angular .cache/haze/day .075 24 > .cache/haze/day-dark.angular
env FLY_JOB=cpu .cache/reserved python3 -B research/haze/polar.py .cache/haze/day.csv .cache/haze/day-dark.angular
.cache/reserved make -s -f Makefile -f research/skycheck/lab.mk BUILD=build-haze -j2 build-haze/skylocal
env FLY_JOB=cpu .cache/reserved build-haze/skylocal .cache/haze/day 4 .075
```

Repeat the three commands that produce `.local`, `.angular` and `.field` for the other four cases. For the last arguments of `haze-local` use `vatn`, `tafjord`, `olden 9 178` and `olden 24 28`, respectively. Give `haze-source` only the map name. It reads the sun direction from the CSV. Supply all five prefixes to `fields.py` to compute the combined norm.

The historical complete-frame benchmark below targets the earlier renderer. Its generator expects superseded `mist.comp` and `mirror.comp` call sites. For current terrain lighting use [this procedure](terrain-air.md#reproduction).

Complete-frame tests use the original renderer and private interchangeable Vulkan passes. The packed reader is also used in the test variants for villages and shoreline stones. The village shadow pass retains its direct read of the scattered RGB field. Set `HAZE_SOURCE=1` for one additional clear-sky terrain-field candidate. Without it the finite-path accuracy comparison uses the same global secondary table in every mode.

```sh
.cache/reserved make -s -f Makefile -f research/haze/lab.mk BUILD=build-haze -j2 build-haze/haze-bench
.cache/reserved env HAZE_SOURCE=1 tools/validate build-haze/haze-bench olden .cache/haze/frame-olden
env FLY_JOB=cpu .cache/reserved python3 -B research/haze/frames.py .cache/haze/frame-olden
env FLY_JOB=cpu .cache/reserved python3 -B research/haze/frames.py --compare-olden .cache/haze/frame-olden
.cache/reserved taskset -c 14 env HAZE_SOURCE=1 build-haze/haze-bench olden 1920 64
```

Available poses are `olden`, `vatn`, `tafjord`, `dusk`, `low`, `waves`, `high`, `upper`, `cloudy` and `back`. The unmodified photographs are needed only with `score.py --areas` and `frames.py --compare-olden`. All generated images, angular maps and measurement logs belong under `.cache/haze`.
