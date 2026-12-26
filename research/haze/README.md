# Finite air paths over mountains and water

This is an opt-in radiometry lab. The game build does not depend on these files. All measurements use Vulkan renders and numerical transport. Reference photographs are read only for native-pixel comparisons. No photo pixel is an input to a shader, lookup table or model parameter. Terrain and derived measurements use © Kartverket under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See [asset provenance](../../assets/SOURCES.md).

## What sets the dark limit

At a diffuse black receiver, the camera still measures light scattered into the finite sightline. The direct contribution depends on visibility **along the path**. A ground shadow only describes its last point. The secondary contribution depends on how much of the bright sky a scattering point can see and on the radiance of the surfaces replacing that sky.

The initial Olden audit sampled one pixel in every 4 × 4 square at the registered 1280 × 786 pose, with clear weather and the sun at heading 193°, elevation 51°. The initial camera curve used gain 12, per-channel Reinhard and sRGB. Engine output evolved during this audit. The display numbers below describe that first snapshot and are included to identify the original discrepancy. Comparisons between newer models use linear radiance divided by extraterrestrial solar irradiance.

| Original Olden aperture | Range km | Sunlit air | Photo RGB | Original render RGB | Black receiver RGB | Black, shared sky profile RGB |
| --- | ---: | ---: | --- | --- | --- | --- |
| Shadowed crowns #1 | 2.862 | 99.96% | 41, 60, 63 | 67, 87, 93 | 43, 59, 85 | 39, 56, 83 |
| Near water #4 | 2.587 | 100% | 19, 137, 146 | 12, 133, 138 | 41, 57, 81 | see raw probes |
| Water around row 640 | 2.110 | 100% | 2, 124, 130 | 0, 131, 133 | 37, 51, 74 | see raw probes |

The crowns' terrain visibility averaged 87.5%. The label of the aperture does not imply a fully shadowed receiver. A spectral water column converted to linear sRGB can contribute signed red, so a black receiver is **not** a per-channel lower bound for all water materials.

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

Monte Carlo used four replicates per band and path. The deterministic calculation at 24 steps differed by under 1% in blue and changed by at most 0.0021 in these units at 48 steps. At distant ρ=.18 its secondary blue estimates were 2.121, 1.363 and 1.512. The larger effect is from replacing the local boundary and obscured sky. The alternative ρ=.075 brackets darker distant terrain. It is not a recommendation to change all regions. The spherical mean without directional convolution gave 1.990, 1.314 and 1.464 at distant ρ=.075. Replacing the lower air integral by one midpoint then changed those values by less than 0.0001.

### Polarization sensitivity

[Schechner et al.](https://cave.cs.columbia.edu/Statics/publications/pdfs/Schechner_AO03.pdf) discuss partial polarization of airlight. The [single-scatter Rayleigh model](https://www.mdpi.com/2072-4292/14/9/2193) gives an ideal degree (1 − cos² θ)/(1 + cos² θ). In `polar.py` only the molecular direct term is polarized. Compensation restores the exposure of unpolarized light. At actual phase angles 84.98° and 81.75°, an ideal camera-up polarizer would take the fields' B ×1000 from 3.74 and 4.20 to 1.64 and 1.92. It also takes crowns from 6.00 to 3.22, and a smooth water reflection of unpolarized sky at (625,640) to 11.6% of its former intensity. This intentionally idealized sensitivity test cannot infer filter use from the JPEG. It also shows why changing only haze would be an inconsistent optical model.
