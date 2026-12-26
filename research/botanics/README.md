# Boreal canopy radiance and shade

[The production shader](../../shaders/botanics.glsl) estimates summer foliage radiance in linear sRGB at three scales. It treats an unresolved stand as a continuous reflecting surface, an isolated crown as a porous volume, and a visible branch cluster as a volume with a known clear path to the eye. A separate transmission function estimates light reaching a forest floor. All calculations run inline. There are no new production GPU resources, CPU jobs, lookups or per-frame allocations. The plots and measurements below are offline calibration and checks.

## Lighting contract

Use unit vectors pointing **outward** to the eye `V` and sun `L`. Pass a unit terrain normal `n` at the scale of a stand, without the rock or grass bump map. `mixPB` contains pine and birch fractions in that order. Their sum must be at most one. Spruce occupies the remainder. For individual trees `species` is unsigned, with 0 for Norway spruce, 1 for Scots pine and 2 for birch.

```glsl
Botanical forest = botanicsForest(n, V, L, mixPB);
vec3 radiance = (lit * direct.rgb / pi) * forest.beam + diffuse * forest.sky;
```

Here `direct.rgb` is irradiance normal to the sun, `lit` is independent sun visibility from clouds, terrain and aircraft, and `diffuse` is incident sky irradiance divided by π. Include terrain sky visibility in `diffuse`. The returned beam already accounts for interception. Apply projected ground coverage to blend the stand into the terrain before aerial perspective.

| Call | Intended use |
|---|---|
| `botanicsForest(n,V,L,mixPB)` | Stand including its average gaps and background. The sky integral uses the local upper hemisphere. |
| `botanicsCrown(outward,V,L,species,skyVisibility,beamVisibility)` | A single crown or clump. `outward` is the normalized outward or bent surface direction. Supply independent external visibility factors in [0,1]. Sky uses the world upper hemisphere. |
| `botanicsBranch(outward,V,L,species,b.sky,branchSun(b,L))` | Foliage on the [branch meshes](../branches/README.md). Use world-space normal and sun for the BRDF. Evaluate `branchSun` with both vectors in the same frame. The final two arguments describe occlusion from other branches of this tree only. Apply terrain and cloud shadows separately. Use the same lighting expression as for the stand and multiply by the branch atlas tint. |
| `botanicsShade(L.z,effectiveLai,mixPB)` | Optional RGB **multipliers** on already lit beam and sky components of separate understorey geometry. The argument is effective plant area per horizontal ground area after clumping. Zero means no canopy. Skip this term where the stand or resolved tree shadows already account for the canopy. |

Use the branch path at vertices when interpolating radiance. Bark has its own reflectance. The normal of a two-sided card may be on the exit side of the crown proxy. Reflecting the normal across the plane perpendicular to `V` reconstructs the entry side of the same chord without changing the branch silhouette.

## Evidence and optical properties

The [Järvselja report by Kuusk et al., revision 04.2015](https://scorpion.to.ee/bgf/jarvselja_db/jarvselja_db.pdf) gives acquisition geometry in Tables 4.3–4.4, closure, crown dimensions and effective area in Tables 6.1–6.4 and measured spectra in Chapter 6. [spectra.py](spectra.py) reads numerical coordinates from vector paths. It uses Fig. 6.2 for diffuse fractions, Fig. 6.18 for birch leaf faces and transmittance, Figs. 6.21, 6.34 and 6.45 for stems and branches, Figs. 6.25, 6.36 and 6.47 for UAVSpec nadir data, and Figs. 6.26, 6.37 and 6.48 for the three CHRIS angles. See the [original field dataset paper](https://doi.org/10.1016/j.rse.2009.01.005).

[foliage.py](foliage.py) reads the mean curves for two needle ages in [Hovi et al. 2022](https://doi.org/10.14214/sf.10683), [supplement Figs. S1.6–7](https://silvafennica.fi/supp_files/article10683/S1.pdf). At 560 nm the estimated Norway spruce reflection and transmission are .1448 and .0868. Table S1.6 gives .1455 and .0875 after averaging the ages. Plot stroke width, interpolation and overlapping curves limit precision. The effective mixture includes unresolved wood. The [Kuusinen et al. 2021](https://www.silvafennica.fi/article/10600/related/10600) ranges for the spectral contribution of wood motivate mixing branch bark at .093, .163 and .156. These are approximate spectral weights. Their use as a twig mixture is a modelling choice.

To reproduce the RGB factors, sample at 1 nm with [CIE D65](https://doi.org/10.25039/CIE.DS.hjfjmt59) and the [CIE 1931 two-degree observer](https://doi.org/10.25039/CIE.DS.xvudnb9b), convert XYZ using the [W3C linear sRGB matrix](https://www.w3.org/TR/css-color-4/#color-conversion-code), and normalize each channel by the response of a perfect white diffuser. Hold endpoints outside each recorded range. CHRIS has only 18 spectral bands. Sparse interpolation at the blue end and replacing spectral products with RGB products introduce error.

| Summer material | Clump reflection | Clump transmission | UAVSpec stand nadir mean | Effective LAI |
|---|---|---|---|---:|
| Norway spruce | .0928 .1222 .0489 | .0531 .0687 .0310 | .0192 .0219 .0075 | 3.76 |
| Scots pine | .1458 .1677 .0928 | .0471 .0657 .0144 | .0293 .0300 .0137 | 1.75 |
| Birch | .1132 .1345 .0679 | .0448 .0624 .0030 | .0301 .0345 .0116 | 2.94 |

A separate airborne check uses the conifer and broadleaf mean spectra of 11 plots each in [Rautiainen et al. 2024, Fig. 6](https://essd.copernicus.org/articles/16/5069/2024/). Digitized D65 means are (.0261, .0285, .0152) and (.0299, .0346, .0117). This is a useful scale check. Dates, age, stand density and environmental conditions vary. The two measured Järvselja birch green values alone span .0207 to .0484.

## Transport model

[Model and coefficient reproduction](model.py) uses double precision. For isotropic two-sided leaf normals the projected-area average of Lambert reflection and transmission has a simple phase function. With `c = dot(L,V)`, leaf reflection `R` and transmission `T`, use

```text
F(c) = sqrt(1-c²) + c asin(c)
P(c) = 2/(3π) F(c) (R+T) + c/3 (R-T)
```

Integrating `P/π` over the sphere yields `R+T`. The GPU uses a cubic in `c²` with exact endpoints, solved by linear minimax fitting on 2,001 points. The maximum absolute error in `F` is .00117 on that grid. Direct evaluation of `d = length(L-V)` preserves small angular separations near the hot spot.

### Closed stands

The model combines the single-scattering path integral with two scales of shadow hiding. [Xiong et al. 2024, Eq. 8](https://amt.copernicus.org/articles/17/1965/2024/) describes the Maignan hot spot, [Kuusk 2022](https://www.sciencedirect.com/science/article/pii/S003442572200222X) measures correlation in a pine canopy, and the [2026 two-layer GORT study](https://www.mdpi.com/2072-4292/18/20/3566) treats crown overlap and background illumination explicitly. The [2025 scaled RTLS study](https://www.frontiersin.org/journals/remote-sensing/articles/10.3389/frsen.2025.1533803/full) documents angular instability at high zenith angles. Here both direct paths have a bounded, continuously differentiable continuation past 60°. The following closure is specific to this renderer.

```text
u = max(dot(n,L),0)                       v = max(dot(n,V),0)
f(x) = x + max(.5-x,0)²
H = 1/(1+d/radians(1.5))                  W = 1/(1+d²/.27²)
BRF = (1+H) [(1-W) P_dense + W P_open] / [f(u)+f(v)]
beam = u BRF
```

The broad scale .27 approximates the mean of the conifer crown diameter to crown-base height ratios 3.6/(23.2−10.8) and 3/(15.9−4.2). Sharing it with birch is an approximation. The dense response scales both measured optical terms by the same per-species, per-channel factor solved for the mean nadir value. The two calibration records use solar zenith 44.3° and 42.35° and their own measured diffuse fractions. The open response uses the directly illuminated clump. Thus at exact backscatter and `u ≥ .5`, beam reaches `2R/3`. Earlier multiplying two hot spot factors could exceed the open-leaf limit for birch. This change also reduced the nine-angle/species luminance RMSE from .00954 to .00762.

A direct evaluation needs four RGB terms. The hot contribution to transmission, `W P_T`, has little energy where `W` is large. Project it onto `(1-W) P_R` and `P_T`, constraining both collinear directions. The three stored RGB vectors then give the same endpoints with an RMS difference of .106% and peak .000091 before path scaling on 10,001 evenly spaced cosines. Sky uses the cosine-weighted integral of the four-term reference at 129 view cosines, 96 Gauss–Legendre elevations and 192 azimuths. A split cubic shares the oblique path variable and these three vectors. Its maximum integrated RGB error is .000079. Directional hemispherical reflectance lies between .0081 and .0469 on this grid.

### Individual crowns and visible clusters

[Forsström et al. 2021](https://doi.org/10.1016/j.rse.2021.112302) measured small trees in a laboratory goniometer. The mean ratios of projected silhouette to total surface area (STAR) were .147 for spruce and .143 for pine. See the [paper](https://aaltodoc.aalto.fi/server/api/core/bitstreams/4bc2d7dd-bd87-400e-9d9e-5f00816c265d/content) and [measurement protocol](https://acris.aalto.fi/ws/portalfiles/portal/56283734/ENG_Hovi_Dataset_composed_DiB.pdf). A sphere with isotropic extinction, diameter optical depth `D` and unit radius has hit probability and projected-area ratio

```text
p_hit = 1 - 2 [1-(1+D) exp(-D)]/D²
STAR = 3 p_hit / (8 D)
```

A shared `D = 1.65` gives .6393 and .1453 respectively. This is a clump-scale proxy. In the 40° light geometry, averaging 400–700 nm over the non-principal, non-cross-plane views gives backward/forward ratios 1.534 and 1.720. The lab reported 1.6–1.7 for conifers. In that study spruce was brighter than pine at nadir across most wavelengths. The adult stand data have the opposite ordering. The third lab species was oak, so it provides no birch validation.

With the outward entry normal `n`, let `v = n·V` and `u = n·L`. At depth `s` on the view chord, the distance to the light-facing surface is `t = sqrt((u-sc)² + s(2v-s)) - (u-sc)`. Condition on a visible hit by normalizing the attenuated integral over `0 ≤ s ≤ 2v`.

```text
beam = P(c) ∫ exp(-.825 [s+t-H min(s,t)]) ds / ∫ exp(-.825 s) ds
```

The two-node rule is fitted against 64-node Gauss–Legendre integration on 32,768 random geometries. On 32,768 fresh geometries its attenuation RMS error is .003106, maximum .01263. Ordinary two-point Gauss gives .009528 and .03442. The escaping fraction per intercepted photon ranges from .0444 to .1427 across the nine channels after integrating the disk and all outgoing directions. Crown sky uses 1,536 orientation samples with 18×48 sky directions and 12 chord nodes. Its nine basis terms are `(1,v,v²)` multiplied by each of `1,n.z,V.z`. There is no extra Lambert cosine on the spherical volume.

For explicit branches the vertex data estimate *unconditional* access to the sun. A visible hit already has a clear path to the eye. Model the correlation of the two binary visibility events as `H W`, giving conditional visibility `q + (1-q) H W` for unconditional access `q`. It reaches one for coincident directions. This correction applies only to within-tree direct occlusion. Sky access remains the baked low-frequency mean. The finite sun disk, individual leaf glints and multi-bounce transport between resolved trees are omitted.

### Light reaching the forest floor

The [2020 review of radiation transfer through heterogeneous canopies](https://gmd.copernicus.org/articles/13/4789/2020/) describes the role of projected area and gap statistics. [Hovi et al. 2024](https://besjournals.onlinelibrary.wiley.com/doi/full/10.1111/2041-210X.14402) compare DART-FT with photon recollision modelling. They find that uncertainty in gaps dominates visible transmission error. [The Finnish fPAR study](https://www.mdpi.com/2072-4292/7/2/1359) uses shoot clumping factors .64 for spruce and .59 for pine. Use these as approximate shoot escape probabilities Ω, with 1 for broadleaf. Multiply both clump terms by `Ω/[1-(1-Ω)(R+T)]` to obtain shoot-scale `r,t`. The returned lower-hemisphere fraction at one interaction is `(r+t)/2 - μ(r-t)/3`, from integrating the phase function. Approximating downward scattering by continued forward propagation gives a positive Poisson transmission

```text
a = effectiveLai [1/2 - (r+t)/4]           b = effectiveLai (r-t)/6
G(μ) = 1 + k (.16608382 - μ⁸)
T(μ) = exp[-(a/μ+b) G(μ)]
```

Mix the coefficients per species before exponentiation. `μ` is the solar elevation sine with a .0001 lower bound to keep an empty canopy finite. The ground or horizon visibility suppresses light below the horizon. This model predicts spatially averaged irradiance, including approximate forward scatter. It does not generate individual sunflecks.

[ground.py](ground.py) uses the [Hovi et al. field data](https://doi.org/10.23729/9a8d90cd-73e2-438d-9230-94e10e61adc9). It fits `k` using only gap fractions on the 36 plots without transmission spectra. The estimate is .425035 for conifers and .036865 for broadleaf. The moment .16608382 is the mean of `μ⁸` under the survey's five-ring area estimator, retaining its effective plant area. Powers 2, 4, 8 and 16 gave gap fit RMS .0460, .0443, .0426 and .0421. The eighth power needs three squarings. A four-point positive quadrature for the same law under cosine-weighted isotropic illumination has RMS .000073 and maximum .000408 on 16,384 new samples against a 128-point integral.

The other 22 plots have 49 readings each across Finland, Estonia and Czechia. They span effective plant area .42–6.32 and mean solar zenith 40–60°. The test computes each observation's solar zenith with the [NOAA solar equations](https://gml.noaa.gov/grad/solcalc/solareqns.PDF), mixes by basal area and averages by plot. Silver birch represents all broadleaves and spruce represents other conifers. In the absence of local measured sky fractions, use the mean of the three Järvselja diffuse spectra, approximately (.101, .160, .268).

| Metric on the 22 other plots | Result |
|---|---:|
| Gap fraction RMS in five zenith rings, spherical → directional | .04245 → .02735 |
| RGB transmission RMSE, isotropic → directional with scattering | .04452 → .04165 |
| RGB RMSE, isotropic gaps with zero scattering | .03591 |
| Directional RGB RMSE assuming all direct or all diffuse illumination | .04093 or .05971 |
| Model and measurement luminance correlation | .983 |

The directional transmission mean (.1746, .1802, .1715) exceeds the measured (.1496, .1504, .1451) by .027 on average. A simpler absorption-only isotropic model scores better in absolute transmission on these plots. The spectral model retains directional gap structure and the measured ordering of the channels. Its strongest residual is JS_BIRCH2, estimated luminance .265 versus observed .146. Some sites have large within-plot variation and the real azimuthal gap pattern can dominate a clear-sky reading. Treat this as a daylight approximation for unresolved gaps. The angular basis was explored during the comparisons. The 22 plots were excluded from coefficient estimation.

## Independent checks

**Angular stand measurements.** The 10 July 2005 CHRIS observations were excluded from the radiometric fit. They share stands with calibration and a revised calibration based on a 2006 helicopter campaign. Solar zenith was 36.6°. The respective view zenith and relative azimuth pairs in degrees were (7.62, −22.46), (37.23, 19.79) and (56.71, 23.43). Compare hemispherical–directional reflectance factors after combining direct and diffuse light. No game exposure or atmospheric overlay enters these values.

| Response over the nine species and angle combinations | RGB RMSE | Linear luminance RMSE |
|---|---:|---:|
| Flat (.032, .067, .027) comparison | .01771 | .01709 |
| Lambertian at each species' measured nadir mean | .02047 | .02041 |
| Coupled stand and clump model | .01116 | .00762 |

Relative to the near-nadir measurement, the three luminance ratios at 37.23° are 1.923, 1.680 and 1.630. The model predicts 1.666, 1.666 and 1.414. At 56.71° it predicts 1.392, 1.389 and 1.363 versus 1.934, 1.636 and 1.782. **The largest stand residual is blue at the most oblique view**, with spruce .0122 predicted versus .0439 observed. [CHRIS calibration work](https://foto.aalto.fi/seura/julkaisut/pjf/pjf_e/2010/PJF2010_Kuusk_et_al.pdf) flags blue band signal and aerosol sensitivity. The Järvselja report §5.4.2 also excludes scene 5707 from the normal atmospheric adjacency correction. The discrepancy cannot be assigned uniquely to measurement or model. No corresponding blue boost was introduced. Forward scatter, low sun, steep slopes and winter are less constrained by these records.

**Olden reflectance.** [local.cpp](local.cpp) samples the actual 10 m Sentinel grid and aligns 100 elevation and surface-height differences per cell. Require at least 90% of these samples to be ≥5 m tall, mean ground elevation 40 to <1,000 m, and B08 > 4.5 B04 to reject non-vegetation. Near level means mean vertical normal component >.96 using 20 m centred ground differences. The [Sentinel-2A surface reflectance tile](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2A_32VLP_20180726_1_L2A) reports `earthsearch:boa_offset_applied`. Use scale .0001 without subtracting the offset twice. See [the Earth Search metadata issue](https://github.com/Element84/earth-search/issues/66). For comparison, integrate measured spectra against the S2A average B03 and B04 curves in the [2026 Sentinel-2 spectral response workbook, version 5](https://sentiwiki.copernicus.eu/web/s2-documents). This uses relative channel sensitivity alone. Actual atmospheric and solar spectral weighting can differ.

| Cells or spectral source | Green B03 | Red B04 |
|---|---:|---:|
| 18,557 dense cells, median | .0396 | .0200 |
| 583 near-level dense cells, median | .0366 | .0199 |
| Same cells, 10th to 90th percentiles | .0290–.0451 | .0154–.0257 |
| 36 near-level cells with mean height ≥15 m, median | .0314 | .0177 |
| Rautiainen et al. airborne conifer mean | .0318 | .0190 |
| Rautiainen et al. airborne broadleaf mean | .0390 | .0214 |

These band measurements check scale only. The observations are not species-labelled, and terrain shadows, seasonal changes, scattered buildings and registration can affect the sample. No spatial colour offset was fitted.

**Mesh integration.** [botanicslod.cpp](../../tests/botanicslod.cpp) renders the actual branch meshes and atlas into linear RGBA16F at three mesh levels and seven illumination/view configurations, using four variants and six yaw angles per species. It counts only occupied pixels and reports beam luminance divided by solar cosine, sky luminance and the corresponding stand responses. At exact backscatter, 43° from the zenith, the original independent-visibility model gave crown/stand direct ratios .51, .53, .42. The conditional branch and open-clump limit gave .89, .89, .98 in a paired comparison on the same initial branch meshes. At the 37° CHRIS geometry the revised mesh estimates were .0386, .0579 and .0502 against the stand's .0413, .0588 and .0523. A stand includes occlusion and background outside a single crown. The isolated near-nadir direct values of .0359, .0470 and .0373 exceed the stand's .0201, .0284 and .0318. A blend must account for neighbours, ground coverage and light interception. Direct luminance changes across mesh levels reached about 17% for some angles. Branch data, geometry and the visibility bake can evolve independently. Repeat the test after changing them.

## Numerical verification and cost

[botanics.cpp](../../tests/botanics.cpp) dispatches the production GLSL on 16,384 deterministic cases, including exact alignment, opposite directions, tangent rays, both sides of cards, random mixtures, visibility extrema and effective area 0–6. The C++ reference uses double precision, the full four-term stand, angle from acos in the narrow peak, a 64-midpoint chord integral, 28×64 midpoint sky quadrature with 20 chord points on 96 cases and 256 midpoint elevations for shade sky on 1,024 cases. Stand reciprocity after removing the incident cosine was checked by cross-multiplication. No difference was visible at six decimal places. Reference quadrature error is included in the following differences.

| Shader term | Relative RMS | Largest absolute difference |
|---|---:|---:|
| Stand beam | .04% | .000118 |
| Stand sky | .20% | .000226 |
| Crown beam | .26% | .000912 |
| Branch beam | .18% | .000918 |
| Crown and branch sky | .94% | .002216 |
| Ground beam | <.01% | <.000001 |
| Ground sky | .02% | .000339 |

RTX 4060 Laptop and Radeon 780M gave matching results to printed precision. The NVIDIA run also passed Vulkan synchronization validation. [The timing shader](../../shaders/botanicstime.comp) writes a packed 4 MiB buffer per 1024² dispatch, uses 8×8 groups, alternates pipelines and includes compute dependencies and timestamps. There are 20 warm-ups per mode and 160 measured samples. Times in microseconds are p50 / p95 / p99 in one run on a busy shared laptop.

| Mode | RTX 4060 Laptop | Radeon 780M RADV |
|---|---:|---:|
| 0 Lambertian | 17.82 / 18.21 / 19.39 | 96.30 / 109.37 / 118.22 |
| 1 Continuous stand | 29.31 / 30.85 / 31.04 | 202.83 / 222.34 / 225.51 |
| 2 Isolated crown | 30.59 / 32.16 / 32.29 | 221.74 / 236.97 / 244.34 |
| 3 Understorey with shade | 32.42 / 33.98 / 34.02 | 223.83 / 240.98 / 246.07 |
| 4 Conditional branch | 32.03 / 32.06 / 33.60 | 227.15 / 244.10 / 250.96 |

In a separate paired 144-sample experiment on the RTX, projecting the full four-term stand onto three lowered median time from 34.24 to 29.28 μs. This shader-only microbenchmark omits geometry, alpha overdraw, texture sampling, atmospheric transport and visibility culling. Clocks varied between runs. The real frame cost depends on stand pixel coverage, register pressure in the containing shader and the number of vertices. These numbers do not predict frame rate.

## Reproduction and credits

The Vulkan tests use only repository sources and the normal C++20 and shader toolchain. Run in the project root. On another host omit the shared workstation reservation and core pin. The last line requires an AMD Vulkan device.

```sh
mkdir -p .cache/botanics
.cache/reserved make -s BUILD=build-botanics -j2 -f Makefile -f research/botanics/lab.mk \
    build-botanics/botanics build-botanics/botanicslod build-botanics/botanics-local
.cache/reserved taskset -c 14 tools/validate build-botanics/botanics
.cache/reserved taskset -c 14 tools/validate build-botanics/botanicslod
.cache/reserved taskset -c 14 build-botanics/botanics
env FLY_GPU=AMD .cache/reserved taskset -c 14 build-botanics/botanics
```

For optional numerical reproduction the tested versions are Python 3.12, NumPy 2.5.3, SciPy 1.18.1 and PyMuPDF 1.28.2. The following inputs are used only for analysis. Exact PDF revisions matter because the measurement scripts address published figures by page and path. The current [ESA workbook listing](https://sentiwiki.copernicus.eu/web/s2-documents) also provides the response functions if the attachment URL changes.

```sh
d=.cache/botanics
mkdir -p "$d"
curl -fsSL 'https://scorpion.to.ee/bgf/jarvselja_db/jarvselja_db.pdf' -o "$d/jarvselja.pdf"
curl -fsSL 'https://silvafennica.fi/supp_files/article10683/S1.pdf' -o "$d/boughs.pdf"
curl -fsSL 'https://essd.copernicus.org/articles/16/5069/2024/essd-16-5069-2024.pdf' -o "$d/scans.pdf"
curl -fsSL 'https://files.cie.co.at/Publications-datasets/CIE_xyz_1931_2deg.csv' -o "$d/CIE_xyz_1931_2deg.csv"
curl -fsSL 'https://files.cie.co.at/Publications-datasets/CIE_std_illum_D65.csv' -o "$d/CIE_std_illum_D65.csv"
curl -fsSL 'https://sentiwiki.copernicus.eu/__attachments/a_ad595cc9fa0018a4e9eb28e1e234124a751149b5933b0b8b1f6b80612eaab586/sentinel-2-spectral-response-functions-v5.xlsx' -o "$d/srf.xlsx"
env FLY_JOB=cpu .cache/reserved python3 -B research/botanics/spectra.py
env FLY_JOB=cpu .cache/reserved python3 -B research/botanics/model.py
```

For ground validation, download the following four individual files from [Fairdata, Laboratory and field data](https://etsin.fairdata.fi/dataset/ace2a123-00ff-4944-951e-eddbe209b70c/data). Store just the filenames together under `.cache/botanics/`. They total about 30 MB. Credit goes to [Aarne Hovi, Daniel Schraik, Jan Hanuš, Petr Lukeš, Zuzana Lhotáková, Lucie Homolová and Miina Rautiainen (2024), Aalto University](https://doi.org/10.23729/9a8d90cd-73e2-438d-9230-94e10e61adc9). © Aalto University, CzechGlobe Global Change Research Institute of the Czech Academy of Sciences and Charles University, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The analysis fits two angular coefficients and computes plot means and errors from the original observations.

- `Laboratory_and_field_data/overview.csv`
- `Laboratory_and_field_data/Forest_inventory/forest_inventory-summary.csv`
- `Laboratory_and_field_data/Hemispherical_photographs/gap_fraction_PAIeff-per_plot.csv`
- `Laboratory_and_field_data/Hyperspectral_measurements_canopy_transmittance/spectra_canopy_transmittance.csv`

For the optional Olden check, reuse the [project survey inputs](../../assets/SOURCES.md) in `.cache/relief/olden{00,01,10,11}-{DOM,DTM}.tif` and `.cache/sentinel/S2A_32VLP_20180726_1_L2A-{B03,B04,B08}.tif`. Adapted surface and terrain elevations © [Kartverket](https://www.kartverket.no/), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Contains modified Copernicus Sentinel data 2018. See the [conditions](https://dataspace.copernicus.eu/terms-and-conditions) and [licence](https://ewds.climate.copernicus.eu/licences/ec-sentinel). These results are visual approximations and imply no endorsement.

```sh
env FLY_JOB=cpu .cache/reserved python3 -B research/botanics/ground.py
env FLY_JOB=cpu .cache/reserved build-botanics/botanics-local > .cache/botanics/local.csv
env FLY_JOB=cpu .cache/reserved python3 -B research/botanics/foliage.py
```
