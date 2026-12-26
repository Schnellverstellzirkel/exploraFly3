# Boreal canopy radiance and shade

[The production shader](../../shaders/botanics.glsl) estimates summer foliage radiance in linear sRGB across viewing scales. It treats an unresolved stand as a continuous reflecting surface, an isolated crown as a porous volume, and a visible branch cluster as a volume with a known clear path to the eye. A separate transmission function estimates light reaching a forest floor. All calculations run inline. There are no new production GPU resources, CPU jobs, lookups or per-frame allocations. The plots and measurements below are offline calibration and checks.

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
| `botanicsShell(q,V,L,species)` | A whole ellipsoidal crown replacing the explicit branch mesh. `q` is the first hit on its unit sphere in scaled coordinates. Keep `V` and `L` in world space. Apply coverage, terrain, cloud and neighbouring tree occlusion separately. |
| `botanicsBranch(outward,V,L,species,b.sky,beamAccess,b.slope)` | Foliage on the [branch meshes](../branches/README.md). After yawing the normal, evaluate `beamAccess = branchSun(b,branchRay(L,species,radius,height))`. Keep the unmodified world sun direction for scattering. The final three arguments describe occlusion from other branches of this tree only. The six-argument overload assumes zero gradient. Apply terrain, cloud and neighbouring tree occlusion separately. Use the same lighting expression as for the stand and multiply by the branch atlas tint. |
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

### Joint visibility on explicit branches

The vertex data estimate *unconditional* access to the sun. A visible hit already has a clear path to the eye. [Myneni et al. 1992](https://misr.jpl.nasa.gov/media/documents/Myneni1992-RSE.pdf) model the resulting hot spot. [PATH_RT 2024](https://www.sciencedirect.com/science/article/pii/S0034425723005370) accounts for correlations at both leaf and crown scales. Here a short approximation targets the actual mesh representation. For unconditional beam access `q`, use

```text
K(d) = (1-d²/4) [(1-p) H + p / (1+d/.27)]
q_visible = q + (1-q) K
```

Both shared path lengths contribute over the hemisphere. When the two rays coincide visibility is one. When they oppose, they share no path. [joint.py](joint.py) estimates one bounded weight `p = .6144665` by least squares over four mesh variants of each of the three species. Its training set contains 396 species and angle combinations at solar zenith 40° and 80°, azimuth 17°, with 128 and 256 pixel tiles. The fitted weights per size were .564 and .665. Geometry, mip levels and the depth approximation affect these values.

[The test](../../tests/botanicslod.cpp) renders two orthographic projections of the same isolated tree. The first records the first hit and depth derivatives from the sun, including alpha-tested foliage and opaque bark. The second follows eye-visible foliage into that map. The receiver depth comparison evaluates the stored plane at the projected location with a .9 mm tolerance. The statistics weight each visible sample by the clump luminance it would return in full sun. This measures the contribution of shadowing separately from pigment or exposure. The following views were excluded from estimating `p`. The held-out 128 and 256 pixel tests use 20° and 60° light zenith. The 384 pixel test uses 15°, 33°, 54° and 74° at azimuth 83°. The same meshes and atlas are used throughout. Depth-map sampling, finite cutout resolution and the book-keeping of coplanar hits limit accuracy. Measured visibility at exact alignment was at least .990.

| Test | RMS visibility error of baked access | With `H W` | With `K` | Relative RMS luminance error with `K` |
|---|---:|---:|---:|---:|
| 128 pixels, 198 cases | .1759 | .0933 | .0345 | 6.37% |
| 256 pixels, 198 cases | .1903 | .1065 | .0262 | 4.28% |
| 384 pixels, 396 cases | .1926 | .1117 | .0275 | 4.20% |

For diffuse light the branch bake represents directional access by `s + m G`, with mean sky access `s`, slope `m` and `G = N·(L.x,L.y,L.z³−.25)`. Use the original normal `N` for access and the reconstructed entry normal `n` for scattering. Project the two extra sky integrals, weighted by `K` and by `(1−K)G`, relative to the unobstructed clump integral. The first uses `(1,V.z)`. The second uses `(N.xy·n.xy, N.xy·V.xy, N.z V.z, N.z n.z, N.z)`. Each projection covers 1,024 orientations, 36×72 sky directions and eight chord points. Clamping once after summing the projections saves sampling each direction.

A separate light-map check integrates 96 equal-area directions over an isotropic sky for six fixed cameras from nadir through 20° below the horizon. All four variants of every species are included. Relative RMS luminance errors across the 18 angle and species combinations were

| Tile and camera yaw | Baked mean alone | With shared paths | With shared paths and gradient | Explicit 96-direction shader integral |
|---|---:|---:|---:|---:|
| 128 pixels, 31° | 21.05% | 8.22% | 1.59% | 1.36% |
| 256 pixels, 73° | 21.39% | 8.53% | 1.77% | 1.07% |

Repeating at 7.33 m height and 2.03 m radius gave 2.35% and 2.77% with the same gradient projection. Changing the baked mean using the exact transformed moment of the axial cubic gave 2.29% and 2.91%. The shader keeps the simpler native mean. These comparisons concern within-tree visibility. The finite sun disk, individual leaf glints, multi-bounce transport between resolved trees and sky anisotropy are omitted.

### A whole ellipsoidal crown

A clump represents one intercepted group of leaves. A projected tree also includes stems, branches and shading by other clumps. [Bruneton and Neyret 2012](https://onlinelibrary.wiley.com/doi/full/10.1111/j.1467-8659.2012.03016.x) use precomputed lighting to connect representations, and [Bailey et al. 2020](https://gmd.copernicus.org/articles/13/4789/2020/) model separate paths within and between crowns. Here [shell.py](shell.py) projects explicit branch lighting onto a low-order function of position and angle. It works without texture or buffer access.

Write `q` for the unit-sphere hit after inverse scaling by the ellipsoid axes and `g = q.xy·(L.xy−V.xy)` for the difference between projected directions. Multiply the original spectral phase by an access fraction bounded to [0,1]. It interpolates from a polynomial to the open backscatter limit with weight `H`. Its basis contains `1, c, g, L.z³, q.z L.z³, V.z², q.z V.z, q.z, V.z, g c`. Only the constant, the vertical gradient and the backscatter limit vary by species. Both spectra remain those of the measured plant material.

[The angular sweep](../../tests/botanicslod.cpp) projects four variants onto a 10×10 grid in the apparent disk. It records luminance in patches with at least four occupied samples and retains an extra bin for protruding geometry. The projection uses a 16 m tree, semiaxes along the trunk of .425, .302 and .350 times height, and horizontal radii 2.35, 2.45 and 2.80 m. The fit includes only patches inside the ellipse. The least-squares objective combines occupied patches weighted by sample count and whole projected means at twice the residual weight. Sky residuals have weight .8 to balance their larger scale. The mean first-hit coordinate on a uniformly projected unit disk is 2/3 times the normalized, inverse-scaled view. This integrates the affine position dependence directly during the fit.

Diffuse light is the upper hemisphere integral of the clipped beam. Two projected weights multiply the same reflection and transmission spectra. The sky projection uses 1,024 shell and view configurations, 30 elevations and 64 azimuths. A separate 777 configurations with 36×72 directions gave relative RGB RMS .475% and maximum absolute difference .001724.

The training sweep used 522 combinations at yaw 11°. Each validation sweep used 594 at yaw 79° with different directions, including views from below. The table gives relative RMS for mean linear luminance on occupied patches within the disk. The comparison uses the isolated clump with beam access proportional to height and sky access ranging from .26 at the base to 1 at the top. The reference is explicit level-0 branch rendering, including bark. The lab gives bark the usual half-dome sky factor. It omits exterior occlusion.

| Held-out shell | Height beam | Projected beam | Height sky | Projected sky |
|---|---:|---:|---:|---:|
| 16 m, 128 pixels | 26.73% | 6.13% | 38.90% | 4.93% |
| 16 m, 224 pixels | 26.77% | 6.23% | 38.63% | 5.12% |
| 7.33 m, radius 2.03 m, 128 pixels | 27.26% | 7.11% | 38.78% | 5.88% |

Local structure is harder. Per-patch errors in the 224-pixel sweep were 16.18% for beam and 12.81% for sky. The fitted shell estimates luminance conditional on seeing tree material. Gaps still matter for integrated energy. At 80° view zenith the three actual silhouettes occupy about .48, .55 and .60 of the ideal ellipse area including outliers. The smooth lighting model alone cannot supply this structure.

### Filtered crowns and external shadow access

`botanicsAtlas(q,V,L,species,gradient,access)` uses whole-tree q.z = 2z/H − 1
(plane estimate plus .35 times normalized template view.z), inverse-yaw
unit V and L, horizontal normal times slope decoded as 2RG − 1 and baked sky B.
The caller handles alpha and bark. The fit includes mean foliage tint.
A 20 × 40 direction quadrature provides the target for seven sky terms.
Fitting used 696 poses and species combinations at 16 m. Over 684 separate
poses, whole-crown luminance RMS against twice-resolution mesh captures
was 4.18/3.99% beam and 2.62/3.32% sky for 8×8/32×32 occupied foliage
averages. At H = 7.33 m and R = 2.03 m the errors were 5.83/5.28% and
2.92/3.44%. These figures exclude parallax, view selection and bark.

`botanicsCoverage` estimates projected area divided by ellipse area from
species and branchRay(V,kind,r,h).z with 1.4–1.9% held-out RMS.
`botanicsOpacity` integrates quadratic density along the scaled unit
sphere chord from entry q with normalized template view. Absolute RMS in
mean area fraction was .0105–.0128. A separate [alpha coverage study](https://cwyman.org/papers/tvcg17_hashedAlphaExtended.pdf)
used 32 views of 12 variants at 64×80 through 4×5. Scaling each tile for
a .5 threshold with 2,048 bilinear samples gave .67–1.31% RMS area error
on 6,144 shifted samples across mip levels versus 27.66% unadjusted at
4×5. Median multipliers were .905, .915, .995, 1.102, 1.337.
This was a static filter experiment.

The 16,384-case Vulkan check passed synchronization validation. Atlas
beam and sky relative RMS were .11% and 3.30%, maximum absolute errors
.000179 and .002915. Coverage absolute error stayed below .000001.
In 160 paired RTX 4060 dispatches at 1024², p50/p95/p99 in µs were
32.38/32.70/33.98 for shell, 31.84/32.16/33.70 for atlas math and
41.66/42.08/43.90 for shell with opacity, excluding texture and raster costs.

In 37 occupied Olden hectares spanning five cover bands, rays from
5–32 core stems per plot tested other stems' nearest of 32 mesh silhouettes
at six azimuths and four vertical cosines μ. For hectare mean survey.b
cover c and fractional trunk height t, external beam access was fitted as
`exp(−c(1.52367 − 1.75696t + .41143t²)/μ)`. Held-out absolute RMS was
.1031 versus .4996 assuming open sky. Equal-weight ring means at
t = .25/.50/.75/.95 were .227/.350/.546/.724 for c ≥ .8 and
.734/.781/.854/.896 for c < .2. This diagnostic assumes flat finite
plots, centre-depth ordering and trunk probes without view conditioning.
Do not apply it over resolved neighbour shadows. Local diagnostics are
under `.cache/botanics/{atlas,shell,verify,field}`.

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

Relative to the near-nadir measurement, the three luminance ratios at 37.23° are 1.923, 1.680 and 1.630. The model predicts 1.666, 1.666 and 1.414. At 56.71° it predicts 1.392, 1.389 and 1.363 versus 1.934, 1.636 and 1.782. **The largest stand residual is blue at the most oblique view**, with spruce .0122 predicted versus .0439 observed. Across species measured blue exceeds the model by .0278 on average, with standard deviation .0028. [CHRIS calibration work](https://foto.aalto.fi/seura/julkaisut/pjf/pjf_e/2010/PJF2010_Kuusk_et_al.pdf) flags blue band signal and aerosol sensitivity. The Järvselja report §5.4.2 also excludes scene 5707 from the normal atmospheric adjacency correction. The discrepancy cannot be assigned uniquely to measurement or model. No corresponding blue boost was introduced. Forward scatter, low sun, steep slopes and winter are less constrained by these records.

**Olden reflectance.** [local.cpp](local.cpp) samples the actual 10 m Sentinel grid and aligns 100 elevation and surface-height differences per cell. Require at least 90% of these samples to be ≥5 m tall, mean ground elevation 40 to <1,000 m, and B08 > 4.5 B04 to reject non-vegetation. Near level means mean vertical normal component >.96 using 20 m centred ground differences. The [Sentinel-2A surface reflectance tile](https://earth-search.aws.element84.com/v1/collections/sentinel-2-l2a/items/S2A_32VLP_20180726_1_L2A) reports `earthsearch:boa_offset_applied`. Use scale .0001 without subtracting the offset twice. See [the Earth Search metadata issue](https://github.com/Element84/earth-search/issues/66). For comparison, integrate measured spectra against the S2A average B03 and B04 curves in the [2026 Sentinel-2 spectral response workbook, version 5](https://sentiwiki.copernicus.eu/web/s2-documents). This uses relative channel sensitivity alone. Actual atmospheric and solar spectral weighting can differ.

| Cells or spectral source | Green B03 | Red B04 |
|---|---:|---:|
| 18,557 dense cells, median | .0396 | .0200 |
| 583 near-level dense cells, median | .0366 | .0199 |
| Same cells, 10th to 90th percentiles | .0290–.0451 | .0154–.0257 |
| 36 near-level cells with mean height ≥15 m, median | .0314 | .0177 |
| Rautiainen et al. airborne conifer mean | .0318 | .0190 |
| Rautiainen et al. airborne broadleaf mean | .0390 | .0214 |

The lowland mixture of .41 spruce, .24 pine and .35 birch projects the Järvselja spectra to B03 .0322 and B04 .0181. Of the 583 near-level cells, 570 are below 490 m where this prior applies. These band measurements check scale only. The observations are not species-labelled, and terrain shadows, seasonal changes, scattered buildings and registration can affect the sample. No spatial colour offset was fitted.

**Mesh integration.** [botanicslod.cpp](../../tests/botanicslod.cpp) renders the actual branch meshes and atlas into linear RGBA16F at three mesh levels and seven illumination/view configurations, using four variants and six yaw angles per species. It counts only occupied pixels and reports beam luminance divided by solar cosine, sky luminance and the corresponding stand responses. At exact backscatter, 43° from the zenith, the revised branch occlusion bake and geometry give crown/stand direct ratios .87, .87 and .94. The 37° CHRIS geometry gives .0424, .0605 and .0506 against the stand's .0413, .0588 and .0523. A stand includes occlusion and background outside a single crown. The isolated near-nadir direct values of .0337, .0458 and .0365 exceed the stand's .0201, .0284 and .0318. A blend must account for neighbours, ground coverage and light interception. Direct luminance changes across mesh levels reached about 17% for some angles. Branch data, geometry and the visibility bake can evolve independently. Repeat the test after changing them.

## Numerical verification and cost

[botanics.cpp](../../tests/botanics.cpp) dispatches the production GLSL on 16,384 deterministic cases, including exact alignment, opposite directions, tangent rays, both sides of cards, random mixtures, visibility extrema and effective area 0–6. The C++ reference uses double precision, the full four-term stand, angle from acos in the narrow peak, a 64-midpoint chord integral, 28×64 midpoint sky quadrature with 20 chord points on 96 cases and 256 midpoint elevations for shade sky on 1,024 cases. Stand reciprocity after removing the incident cosine was checked by cross-multiplication. No difference was visible at six decimal places. Reference quadrature error is included in the following differences.

| Shader term | Relative RMS | Largest absolute difference |
|---|---:|---:|
| Stand beam | .04% | .000118 |
| Stand sky | .20% | .000226 |
| Crown beam | .26% | .000912 |
| Ellipsoid beam | .10% | .000196 |
| Ellipsoid sky | .50% | .000915 |
| Branch beam | .19% | .000969 |
| Crown sky | .94% | .002216 |
| Branch sky, uniform access | 1.90% | .002089 |
| Branch sky, directional access | 2.25% | .002818 |
| Ground beam | <.01% | <.000001 |
| Ground sky | .02% | .000339 |

RTX 4060 Laptop and Radeon 780M gave matching results to printed precision. The NVIDIA run also passed Vulkan synchronization validation. [The timing shader](../../shaders/botanicstime.comp) writes a packed 4 MiB buffer per 1024² dispatch, uses 8×8 groups, alternates pipelines and includes compute dependencies and timestamps. There are 20 warm-ups per mode and 160 measured samples. Times in microseconds are p50 / p95 / p99 in one run on a busy shared laptop.

| Mode | RTX 4060 Laptop | Radeon 780M RADV |
|---|---:|---:|
| 0 Lambertian | 23.20 / 23.36 / 24.86 | 66.89 / 95.94 / 97.22 |
| 1 Continuous stand | 38.43 / 38.56 / 40.10 | 104.36 / 201.70 / 204.35 |
| 2 Isolated crown | 40.13 / 40.19 / 41.82 | 112.73 / 220.70 / 221.90 |
| 3 Understorey with shade | 42.46 / 42.75 / 44.13 | 113.13 / 223.26 / 225.79 |
| 4 Conditional branch | 44.54 / 44.67 / 46.24 | 126.48 / 245.91 / 248.51 |
| 5 Ellipsoidal crown | 37.98 / 38.21 / 39.87 | 99.31 / 193.77 / 195.81 |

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

To regenerate the branch measurements, run the following after building the tests and obtaining the spectral data. These are isolated analysis passes. They draw hundreds of view and sun combinations and read back linear render targets. Only small aggregated CSV files are retained.

```sh
d=.cache/botanics/pair
mkdir -p "$d"
for n in 128 256
do
    .cache/reserved taskset -c 14 build-botanics/botanicslod pairs "$n" > "$d/train$n.csv"
    .cache/reserved taskset -c 14 build-botanics/botanicslod sky "$n" > "$d/sky$n.csv"
    .cache/reserved taskset -c 14 build-botanics/botanicslod short "$n" > "$d/short$n.csv"
done
.cache/reserved taskset -c 14 build-botanics/botanicslod check 384 > "$d/check384.csv"
env FLY_JOB=cpu .cache/reserved python3 -B research/botanics/joint.py

d=.cache/botanics/shell
mkdir -p "$d"
.cache/reserved taskset -c 14 build-botanics/botanicslod shell 128 > "$d/train.csv"
.cache/reserved taskset -c 14 build-botanics/botanicslod shell-check 128 > "$d/check.csv"
.cache/reserved taskset -c 14 build-botanics/botanicslod shell-short 128 > "$d/short.csv"
.cache/reserved taskset -c 14 build-botanics/botanicslod shell-check 224 > "$d/fine.csv"
env FLY_JOB=cpu .cache/reserved env OPENBLAS_NUM_THREADS=1 python3 -B research/botanics/shell.py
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
