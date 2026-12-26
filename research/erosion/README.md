# Metre-scale detail between surveyed terrain vertices

The grounded constraint is the 10 m game lattice. A 1 m bare-earth survey of two Norwegian mountain sites shows about 14.5° of local RMS normal variation on 2 m chords. Bilinear interpolation of the 10 m elevations gives 4.4–4.7°. The continuous reconstruction here gives **14.18° at Vatn and 14.80° at Olden**. At the renderer's finest 2.5 m triangles the corresponding numbers are 10.83° and 11.05°.

This is a calibrated statistical surface. The actual location of a particular unknown boulder or rock shelf remains uncertain. For minimum pointwise altitude error, the deterministic bounded interpolator alone won on both main sites. Adding the missing slope variation costs some positional fidelity. The files here are a standalone prototype and an isolated terrain vertex experiment. The ordinary build and flight model have no dependency on them.

## Using the surface

Include [erosion.glsl](../../shaders/erosion.glsl) after [grid.glsl](../../shaders/grid.glsl). The proposed sampled resources are the existing R16_UNORM terrain and, for elevated lakes, the existing R8_UNORM lake mask. Both need the usual clamp-to-edge sampler. Use absolute atlas coordinates after the existing geomorph. Keep the existing path on coarser patches and apply the same rule to the reflection depth pass.

```glsl
float h = tile.z >= 1. ? elevation(heights, grid, cell)
                       : erosionHeight(heights, grid, cell, lakeMask);
vec3 sampleInfo = erosionSurface(heights, grid, cell, lakeMask);
vec3 normal = normalize(vec3(-sampleInfo.yz, 1.));
```

The two queries above illustrate separate uses. Only the first is needed for vertex displacement. The second returns height in metres and the partial derivatives east and north in m/m. Each function also accepts a **fixed** water height in metres in place of the mask. Passing 0. protects only the ocean. Never pass the reflection plane selected by the moving camera. There is no view, frame, FOV or time input to the surface. The variation is tied to positions in one fixed atlas layout. Repacking the atlas can change the realization.

[erosion.hpp](../../engine/erosion.hpp) provides `fly::erosion::height(field,x,y,lakes.water)` and `fly::erosion::surface(field,x,y,lakes.water)` for absolute game metres, also with a single fixed level overload defaulting to zero. The mask must match the terrain dimensions. The CPU reference uses doubles and dual numbers. Its domain and outside height of −112 m follow `Terrain::elevation`. The rendering shader uses FP32 and an explicit chain rule. It assumes valid drawn atlas coordinates, with clamping at the texture boundary.

For vegetation and aircraft contacts, interpolate the same three displaced triangle vertices that the renderer uses. A continuous point query can differ appreciably on cliffs. For shading, a normal computed from this field already includes 2–10 m slope detail. A material that also includes this range needs frequency separation and footprint filtering. The depth-only experiment leaves climate normals and rock optics untouched.

## What informed the design

* [Schott et al., SIGGRAPH 2024](https://perso.liris.cnrs.fr/apeytavi/website/publication/hal-04565030/) use different erosion and deposition processes at successive scales. The survey already resolves the large landforms. Limiting the model to the unresolved scales leaves their anchor elevations intact. This prototype does no hydraulic routing or time evolution.
* [Grenier et al., Computer Graphics Forum 2024](https://onlinelibrary.wiley.com/doi/10.1111/cgf.14992) tie procedural patterns to slope and terrain shape. [Guehl et al., SIGGRAPH 2025](https://pascalguehl.github.io/siggraph2025-wave-noise/) show how much structure is available in procedural wave fields. [Huftier et al., 2026](https://onlinelibrary.wiley.com/doi/10.1111/cgf.70389) work from iso-contours. Those ideas motivated separate lateral variation and modulation of contour spacing. This implementation uses two bounded value fields and an analytic, increasing height transform.
* [Shi et al., September 2026 preprint](https://arxiv.org/abs/2609.29864) reuse local coefficients when querying a continuous DEM. Here a small fixed stencil derives the coefficients from the existing grid. Parameters are fitted against grouped statistics. There is no neural runtime, external model or high-resolution residual atlas.
* [Doane et al., AGU Advances 2024](https://agupubs.onlinelibrary.wiley.com/doi/10.1029/2024AV001264) motivate measuring roughness at several scales. The tests below use height, slope direction, reversals, normal variation and second differences. Agreement in one RMS statistic can hide a strong grid imprint.

## Surface and bounds

### Shared tangent field

Use a 4 × 4 stencil for the four corners SW, SE, NW, NE. For each axis take signed secants `a,b` through the vertex, oriented into this patch. Let `d` be the smaller absolute secant when signs agree and zero otherwise. Use `m = clamp((a+b)/2, −1.5d, 1.5d)`. Reversing the axis changes the tangent's sign. Each vertex thus supplies one world tangent shared by adjacent cells. [Monotone bicubic interpolation](https://epubs.siam.org/doi/10.1137/0722023) gives the background on restricting Hermite derivatives. Our particular requirement is a convex height bound in each patch.

Write `B(z,x,y)` for bilinear interpolation, `S(t)=t²(3−2t)` and `U(t)=t(1−t)`. The cubic with zero mixed derivatives is

```
H(z,mx,my,x,y) = B(z,S(x),S(y))
                 + U(x) B(mx,x,S(y)) + U(y) B(my,S(x),y)
```

A Bézier control next to a corner differs from it by a third of the inward tangent for each step. Each contribution points toward one adjacent height and is bounded by half its difference from the corner. An interior control adjacent in both axes remains a convex combination of three corners. Hence all 16 controls, and the whole interpolant, stay within the four corner extrema. That also preserves the patch bounds used for visibility and clearance in [patches.cpp](../../engine/patches.cpp).

### Lateral detail

At each vertex form `c = |aₓ−bₓ| + |aᵧ−bᵧ|` in metres and `s² = ((aₓ+bₓ)² + (aᵧ+bᵧ)²) / 400`. These measure curvature at the grid scale and squared grade. Interpolate the following four-corner fields with `B` at `S(x),S(y)`.

```
A = c / (c (1 + 0.04 s²) + 0.5)
β = 0.875 s² c / ((1+s²)(c+0.5))
```

Both vanish on a locally planar stencil. At grid boundaries their transverse derivatives vanish. Rotate and scale the cell coordinates by the matrix with rows (3.375, 1.5625) and (−1.5625, 3.375). Use smoothed bilinear value noise from two 16-bit components of a [PCG permutation](https://jcgt.org/published/0009/03/02/paper.pdf) per noise lattice vertex. This gives horizontal pitch 2.69 m. The signal has bounded support in value, with no hard spectral cutoff. Split integer and fractional coordinates before multiplying by dyadic coefficients in FP32.

For each fractional coordinate `t`, noise component `n` and integer cell index `i`, use

```
q  = (−1)^i A n (1−2.5 U(t))
t′ = t + U(t) q (1.5−0.5q²)
```

For |q| ≤ 1 the odd cubic stays in [−1,1]. Consequently `t′` remains in [0,1] and both endpoints are exact. Alternating signs compensate for the opposite derivatives of `U` at opposite ends. The surface and derivatives agree across dry edges. A simpler `t′=t+(−1)^i U(t) 0.7 A n` matched average roughness, yet left a pronounced power modulation at the grid period. The odd cubic reduces that modulation and the extreme slope tails.

### Steep contours

A fully 3D warp in an early experiment produced frequent artificial back-facing slopes. Use a strictly increasing transform of elevation to alter the spacing of contours. A second value field with pitch 22.19 m and rotation rows (0.375, −0.25), (0.25, 0.375) produces phase `φ=1.75 n₂`. The band span L is 8 m. Define

```
q = z/L + φ
k = floor(q)
f = q − k
G = (−1)^k L f (1−f)
T(z) = z + β G
```

For fixed β,φ the derivative is continuous and lies in [1−β,1+β], at least 0.125. At full strength β=1 the minimum increment over an interval of length d is bounded below by `d²/(2L)` for d ≤ L, from integrating the triangular derivative around its minimum. For longer intervals the shift at either end is at most L/4, giving a lower bound `d−L/2`. Call this bound `D(d)`. Use the transformed tangent `mix(m, clamp(m, −1.5D(d), 1.5D(d)), β)`. The cap now holds for every phase and strength. Interpolate transformed heights and tangents with `H` at warped coordinates. Invert `T` using the stable quadratic root for fractional transformed elevation r, with `w = (−1)^k β`.

```
f = 2r / (1 + w + sqrt((1+w)² − 4wr))
```

The inverse maps each band onto itself, preserving the original corner bounds. The GLSL derivative differentiates the cubic and warp first. For shifted height `Y=T(z)`, use `∇z = (∇Y − G ∇β − β L G_z ∇φ)/(1+β G_z)`. An increasing vertical transform alone cannot guarantee monotone terrain in XY when strength, phase and lateral coordinates vary. The measured reversal rate below checks this risk.

### Shorelines and level transitions

Blend back to the original bilinear surface using smooth interpolation of 0/1 flags at survey vertices. A vertex is protected if its 3 × 3 neighborhood reaches 3/16 m above sea level or lower, or spans the supplied water level within that tolerance. All four vertices of a crossing cell are therefore protected.

For multiple elevated lakes use one [Vulkan gather](https://docs.vulkan.org/spec/latest/chapters/textures.html) from the mask already used in [land.comp](../../shaders/land.comp). Protect each vertex whose R8 code is positive. The 5 × 5 binomial mask in [lakes.cpp](../../engine/lakes.cpp) has strictly positive integer weights. Two diagonally adjacent vertices share all taps except one row and one column, whose total weight is at most 31. If any corner exceeds the lake threshold 0.448 × 255, some nonzero contribution must be shared with each other corner. A bilinear footprint cannot exceed its greatest corner. Thus any cell reached by classified lake water has all four flags set. A changed filter or threshold requires rechecking this argument.

The protected bilinear band is C⁰ and carries its original slope discontinuities. The added stochastic part remains C¹ including through the transition. On dry ground the whole reconstruction is C¹. At integer knots `erosionHeight` calls the original elevation path to match the exact device arithmetic when the fine mesh collapses into the 10 m mesh. Vertex positions and triangle ordering remain the renderer's.

## Measurements on the elevation model

Source adapted from [© Kartverket](https://www.kartverket.no/) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), via the [Høydedata DTM service](https://hoydedata.no/arcgis/rest/services/DTM/ImageServer), downloaded 26 December 2026. See [asset provenance](../../assets/SOURCES.md) and [geology registration checks](../geology/README.md). The game fuses elevation sources, shifts levels and constructs fictional coasts. The surveys share source data across resolutions and include interpolation and acquisition artifacts. These results measure agreement with retrieved terrain rasters. Do not use the game for navigation.

### Registration, calibration and diagnostics

* The 4096² fused grids before coastline construction use 10 m spacing, rows running north. Vertex (2048,2048) in ETRS89 UTM 32N corresponds to E397000 N6879200 for Fjord, E379200 N6845000 for Olden. The fine EPSG 25832 area rasters are sampled at pixel centres and flipped once. Use the same shifts as the game, −2.5 m and −34.05 m, then undo the shift for height errors.
* Follow [the geology mask](../geology/verify.py) exactly on each 1024² 1 m window. Retain positive elevations within 12 m of the 3 × 3 median, erode by 12 cells, and require grade over 0.04 on the bilinear field smoothed with a Gaussian of σ=4 m. The macro normal comes from that smoothed field. Angular RMS is the RMS angle between that normal and each surface's own central-difference normal on a 2 m chord. It quantifies local variation. It does **not** measure pointwise angular error against the survey.
* Grade edges are 0.04, 0.25, 0.55, 1, 1.7, 3 and 50 m/m. D1, D2, D4 and D8 give the pooled RMS over east and north of `[z(p+d)−2z(p)+z(p−d)]/(2d)` for d in metres. Residual gradients along and across the macro slope use the deterministic bounded surface as the reference. The grid phase check groups samples by integer metre offset modulo 10 in both axes. It reports the coefficient of variation across 100 angular RMS values, for grades 0.25–3.
* Four nonoverlapping 1024² sections of the Olden DTM tiles provide 3,631,841 valid calibration points. Use the southwest quadrant of tiles 00, 01 and 10, and the northeast quadrant of 11. The faster parameter sweep uses four distributed 256² subwindows in each, with 8 m edge exclusion for differences, totaling 786,679 points. The `--fit` score pools squared log ratios of angular RMS, D1, D2 and D4, weighted by the square root of group size over the five steeper grade bins and the whole subset. The gentle bin enters only through the pooled score. This emphasizes rock and cliffs.
* `--fit` reproduces a local sensitivity sweep. We also checked height fidelity, inversion stability and grid imprint. The plain warp scored 0.146 with 14.7% grid variation. The final choice scores 0.151 with 6.3% variation, 14.26° against 14.43° measured and 2.1% higher altitude RMSE than bilinear on the subset. A 10 m vertical span lowers this score to 0.141 but raises that height penalty to 4.0%. The 8 m span also allows exact binary conversion. The other windows were used as development and transfer checks. They are geographically separate from the calibration sections, with no claim of blind evaluation.

### Continuous samples

All angles are in degrees. B, C and S mean bilinear, bounded cubic only and final stochastic surface respectively. The altitude columns are pointwise RMSE against the 1 m raster, in metres.

| Site | Samples | NDH angle | B angle | C angle | S angle | B height | C height | S height |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Calibration | 3,631,841 | 13.919 | 4.686 | 5.464 | 13.809 | 1.762 | 1.570 | 1.769 |
| Vatn | 796,035 | 14.510 | 4.385 | 5.564 | 14.177 | 1.425 | 1.279 | 1.494 |
| Olden | 812,608 | 14.818 | 4.674 | 5.646 | 14.803 | 2.412 | 2.133 | 2.363 |
| fjShore | 911,381 | 15.128 | 5.565 | 6.592 | 15.001 | 2.381 | 2.102 | 2.311 |
| fjMid | 996,826 | 12.313 | 3.818 | 4.666 | 10.407 | 0.983 | 0.863 | 0.979 |
| olHigh | 1,000,000 | 0.456 | 0.073 | 0.091 | 0.285 | 0.019 | 0.019 | 0.020 |
| olSlope | 995,924 | 15.053 | 5.372 | 6.310 | 14.343 | 1.642 | 1.456 | 1.677 |

The strongest remaining terrain discrepancy is on the steepest cliffs. At grades over 3 in Olden the measured angular RMS is 20.20°, S gives 15.56°. Residual slope RMS along and across grade is 3.06/1.55 measured and 1.43/0.98 reconstructed. Preserving cell extrema limits relief on those faces. The more reliable way to recover their specific shelves is to supply finer measured geometry. Gentle terrain is also underpowered, with 5.15° against 10.32° in Olden's lowest grade bin. This Norwegian fit is unvalidated in dunes, grasslands or other surveys.

| Site and metric | NDH | B | Plain warp | S |
|---|---:|---:|---:|---:|
| Vatn angular grid variation | 1.7% | 20.0% | 13.7% | 6.1% |
| Olden angular grid variation | 1.9% | 19.3% | 13.2% | 5.6% |
| Vatn D1 / D2 / D4 / D8 | .238 / .303 / .304 / .280 | .047 / .075 / .108 / .151 | .256 / .304 / .255 / .217 | .257 / .302 / .252 / .216 |
| Olden D1 / D2 / D4 / D8 | .449 / .512 / .503 / .459 | .078 / .123 / .178 / .248 | .414 / .441 / .359 / .334 | .415 / .438 / .356 / .333 |

The 0.5 m service checks reuse the central 512 m of the same scenes. The service may resample the source, so pixel spacing alone gives no independent accuracy guarantee. On a 1 m chord and grades over 1.7, count a reversal if the local gradient projects negatively onto the macro gradient.

| Site | NDH angle RMS / p99 | S angle RMS / p99 | NDH reversals | S reversals |
|---|---:|---:|---:|---:|
| Vatn | 23.39 / 59.23 | 21.84 / 56.10 | 0.147% | 0.167% |
| Olden | 21.48 / 53.82 | 20.98 / 54.44 | 0.051% | 0.132% |

The point derivative includes finer variation than finite chords. Over the whole 0.5 m crop, the analytic model gives 17.83°/18.68° in Vatn/Olden, its 1 m chords give 17.02°/17.83°, and the survey chords give 19.51°/16.92°.

### What reaches the mesh

`--mesh` samples the actual SW–NE triangle diagonal in [relief.cpp](../../engine/relief.cpp) at the NDH pixel centres, without LOD collapse. Spacings below 2.5 m are prospective. The last columns measure absolute deviation from the continuous model, useful for assessing contact placement.

| Vertex spacing | Vatn angle | Olden angle | Vatn height RMSE | Olden height RMSE | Vatn p95 gap | Olden p95 gap |
|---|---:|---:|---:|---:|---:|---:|
| 10 m | 6.381° | 6.183° | 1.429 m | 2.414 m | 2.023 m | 2.949 m |
| 5 m | 7.830° | 7.683° | 1.398 m | 2.291 m | 1.494 m | 2.229 m |
| 2.5 m | 10.828° | 11.054° | 1.428 m | 2.293 m | 0.742 m | 1.142 m |
| 1.25 m | 12.571° | 13.055° | 1.464 m | 2.329 m | 0.254 m | 0.400 m |
| 0.625 m | 13.693° | 14.271° | 1.484 m | 2.352 m | 0.071 m | 0.112 m |
