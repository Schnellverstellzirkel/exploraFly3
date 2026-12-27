# Close-range boreal trees

This module builds Norway spruce (*Picea abies*), Scots pine (*Pinus sylvestris*) and a summer silver birch (*Betula pendula*) proxy. The crown survey, species placement, sun and sky irradiance, wind and far-field renderer are separate. All branch geometry and all texture samples are generated from formulas. No photograph, scan, downloaded tree, pretrained model, or external game texture is part of these meshes.

The [directional crown atlas](atlas/README.md) projects these same meshes for more distant trees.

## Reproduction

Run in the project directory. The reserved wrapper is for the shared development machine. It can be omitted on another host. The gallery and benchmark use the engine's offscreen Vulkan device, pass setup and texture upload path.

```sh
mkdir -p .cache/branches
.cache/reserved make -s BUILD=build-branches -j2 -f Makefile -f research/branches/lab.mk build-branches/branches build-branches/branchesview
.cache/reserved taskset -c 14 build-branches/branches 5
.cache/reserved tools/validate build-branches/branchesview gallery
.cache/reserved taskset -c 14 build-branches/branchesview stats
.cache/reserved taskset -c 14 build-branches/branchesview light
.cache/reserved taskset -c 14 build-branches/branchesview short
.cache/reserved taskset -c 14 build-branches/branchesview motion
.cache/reserved taskset -c 14 build-branches/branchesview bench 64
.cache/reserved taskset -c 14 build-branches/branchesview dense 64
```

The gallery uses full-resolution engine meshes and the production shader decoding functions in a diagnostic scene. For the gallery, rows run from spruce through pine to birch. Columns show variants from 0 to 3. The orthographic views keep projected size constant so switching levels can be inspected without perspective changes. The bench uses a seeded, slightly irregular 5 m grid of trees, each with a separate height, yaw, radius and variant. The frustum test and 40, 90 and 140 m range bins are illustrative. Frame timings exclude page extraction, geographic placement and the rest of the scene. The full game may have different coverage, depth rejection and shading costs.

## Interface

Build both `engine/branches.cpp` and `engine/branches_atlas.cpp`. Instantiate `fly::branches::Library` once with `fly::branches::build()`. Upload vertices and indices together into immutable device-local memory. Keep the 16-bit index offset at `vertices.size() * sizeof(Vertex)`. The shader uses an SSBO of `uvec4` addressed by `gl_VertexIndex`. Bind the index stream with `VK_INDEX_TYPE_UINT16`. For each populated instance bin take `d = draw[species][variant][level]` and call `vkCmdDrawIndexed(cmd, d.indexCount, count, d.firstIndex, int(d.firstVertex), firstInstance)`. Set `VK_CULL_MODE_NONE` and enable reverse-depth writes.

The unit vertex position scales by crown radius on both horizontal axes and by tree height on Z. Yaw rotates the scaled position and the precomputed lighting normal. The root collar sits at zero elevation. A short hidden stem descends below the ground to meet sloping surfaces. Atmospheric and landscape lighting stay with the owner of the forest pass. The library stores per-tree internal visibility only. Avoid applying the tree's own stand shadow a second time.

`shaders/branches.glsl` holds the decoding and shading helpers. Fetch `BranchVertex v = unpackBranch(vertices[gl_VertexIndex])`. After rotating the normal, evaluate `branchSun(v, branchRay(worldSun, uint(species), radius, height))` with a unit direction toward the sun. Pass the original world sun direction and the returned beam visibility to `botanicsBranch`. Evaluate the sky and beam response at the vertex, then interpolate radiance and UV. Use `branchBark(species, v.point.z, v.tint)` as the linear albedo when `v.tint < 0`. Other vertices use the leaf response in [botanics](../botanics). Tint sign is constant over a triangle. Upload the atlas as `VK_FORMAT_R8G8B8A8_UNORM` with `Library::width` and `Library::mips` and a clamped trilinear sampler. The fragment shader makes one unconditional texture lookup, discards texels below `branchCut`, then multiplies radiance by `branchTint(texel, tint)`. No screen noise, view rotation of the geometry or time-dependent threshold is used.

## Research and model

### Tree architecture

The [Finnish UAS and airborne laser survey by Ribas Costa et al.](https://pmc.ncbi.nlm.nih.gov/articles/PMC9303749/) distinguishes a deep conical spruce crown from the shorter, upper elliptical crown of Scots pine and the longer birch canopy. The [Nordic laser-scanning study of mixed conifers](https://d-nb.info/1275811876/34) measured mean live crown length fractions of about 46% for overstory spruce and 32% for overstory pine. The [Järvselja forest report by Kuusk et al.](https://scorpion.to.ee/bgf/jarvselja_db/jarvselja_db.pdf) gives stand-specific heights, crown lengths, radii, stem diameters, optical measurements and gap curves in Tables 6.1–6.4 and Figs. 6.16, 6.32 and 6.43. These are ecological references from Finland and Estonia. Species mixtures and stand history in Norway can differ significantly.

The generator uses a common skeleton through all levels. A small crown base fraction gives a long live crown near open ground. A larger fraction gives the pruned lower crown of a crowded tree. The shift is consistent with the [effect of stem density in Scots pine](https://pmc.ncbi.nlm.nih.gov/articles/PMC8959813/). Whorl phase is randomized in accordance with the [terrestrial laser study of surviving branch divergence angles](https://www.sciencedirect.com/science/article/pii/S0022519320304227), which finds broad directional distributions. [Norway spruce growth data](https://bioresources.cnr.ncsu.edu/resources/crown-architecture-and-structural-development-of-young-norway-spruce-trees-picea-abies-karst-a-basis-for-more-realistic-growth-modelling/) support a single leader and light-dependent lateral development. The number of surviving branch groups, taper, lengths and random perturbations here are procedural approximations.

The two conifers have different needle spacing, length and branching. [Scots pine](https://www.woodlandtrust.org.uk/trees-woods-and-wildlife/british-trees/a-z-of-british-trees/scots-pine) produces paired needles and reddish upper bark. [Norway spruce](https://www.woodlandtrust.org.uk/trees-woods-and-wildlife/british-trees/a-z-of-british-trees/norway-spruce) has short needles, a pointed leader and fine hanging branching. [Silver birch](https://www.woodlandtrust.org.uk/trees-woods-and-wildlife/british-trees/a-z-of-british-trees/silver-birch) has toothed, roughly triangular leaves and pale, dark-fissured bark. The nominal lengths approximate the centimeter scales used in [3D radiative transfer work](https://www.mdpi.com/2072-4292/13/2/297). [High-precision shoot scanning](https://www.sciencedirect.com/science/article/pii/S0034425723001190) and the [2025 study of shoot STAR](https://www.sciencedirect.com/science/article/pii/S0034425724005467) make clear that gaps between needles matter. The masks retain those gaps and do not claim scanned morphology. Variation in instance scale also changes the apparent size of individual leaves.

### Crown opacity and measurement limits

[Kuusk et al.](https://scorpion.to.ee/bgf/jarvselja_db/jarvselja_db.pdf) show the three stands in Figs. 6.12, 6.28 and 6.39. Their spruce photograph shows drooping, bare lower whorls. Pine carries fewer of these, while mature birch retains dark scars on the pale stem. Short tapering branches, forked birch leaders and the bark patterns approximate this appearance. Sprays start on the polygonal centreline of each parent. At the coarser levels a two-triangle patch folds along its shared edge. Its centre passes through the middle of the curved stem while keeping both endpoints on the stem. This preserves bend at the same vertex and triangle count as a flat patch.

To reproduce the opacity estimates, prepare the report as described in [botanics](../botanics) and run `python3 -B research/branches/gap.py`. The program reads vector polylines from the summer hemispherical gap plots in Figs. 6.43, 6.32 and 6.16. It averages over 0–5 degrees from zenith. Let $M$ be summed crown-disc area per unit land area, $C$ the fraction inside at least one crown disc and $g$ the measured gap fraction. The fraction $c$ of a crown disc covered by the opaque projection of a single tree must be at least $(1-g)/M$ for the same population. One illustrative estimate assumes only single and double coverage, statistically independent occlusion inside overlapping discs, and uniform opacity. The double-covered fraction is $M-C$ and the single-covered fraction $2C-M$. Hence

$$1-g = (2C-M)c + (M-C)(2c-c^2) = Mc-(M-C)c^2.$$

| Stand | M | C | Measured g | Lower bound | Estimated c | First model | Revised model |
|---|---:|---:|---:|---:|---:|---:|---:|
| Spruce | 1.25 | .90 | .326 | .539 | .662 | .464 | .667 |
| Scots pine | .79 | .74 | .455 | .690 | .723 | .592 | .740 |
| Birch | 1.09 | .80 | .340 | .606 | .759 | .678 | .761 |

The mesh column uses the opaque area of the nearest level from above, divided by the nominal crown disc, averaged over four variants. The initial conifers were too sparse even for the nominal lower bound. Updating the whorls, radial growth profile, hanging shoots, scaffold forks and branch pitch brought all three species into this range. The model was calibrated against those values. Mixed stands, multilayer structure, camera placement, woody elements, noncircular crowns and spatial correlation all limit the inference. The photographs supplied with this project show distant forest at a scale insufficient to measure the shapes of individual shoots. No independent statistical validation against close Norwegian tree surveys is implied.

### Filtering and geometry

[Real-Time GPU Tree Generation](https://gpuopen.com/download/Real-Time_GPU_Tree_Generation.pdf) demonstrates how procedural branch hierarchies and specialized mesh generation reduce memory per tree. [Epic's current Nanite foliage work](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-foliage) uses repeated branch assemblies and voxel approximations when subpixel geometry loses its apparent volume. This engine uses portable indexed draws without a work graph or a general meshlet rasterizer. Here a branch is an actual oriented 3D assembly of smaller shoots, reused through instancing. Orthographic projection of those same shoots into an atlas provides coarser pieces. This removes the runtime cost of generating millions of individual needles. Deliberately retaining several layers of oriented groups still incurs overdraw and a discrete LOD transition.

[NVIDIA's memory guidelines](https://developer.nvidia.com/blog/advanced-api-performance-memory-and-resources/) recommend narrow indices where possible. [AMD's geometry notes](https://gpuopen.com/learn/mesh_shaders/mesh_shaders-from_vertex_shader_to_mesh_shader/) describe local index reuse. Consecutive triangles in this library reference neighboring vertices in a branch strip. The 16-byte vertex carries normalized position, normal, per-vertex irradiance access coefficients, material tint and UV. The output needs no per-frame mesh allocation. [NVIDIA's shader guidance](https://developer.nvidia.com/blog/advanced-api-performance-shaders/) highlights the risk of losing early depth rejection with alpha testing. The intent is to keep the surviving fragment path to one texture fetch and a multiplier.

An uncorrected box mip chain makes thin, sparsely covered foliage vanish under binary clipping. [Castaño (2010)](https://the-witness.net/news/2010/09/computing-alpha-mipmaps/) describes alpha adjustment for coverage. [Wyman and McGuire (2017)](https://research.nvidia.com/labs/rtr/publication/wyman2017hashed/) analyze stable threshold noise, useful when a fragment-level stochastic estimator and temporal reconstruction are appropriate. [Castaño's 2026 mipmap notes](https://www.ludicon.com/castano/blog/2026/02/runtime-mipmap-generation/) also discuss premultiplied filtering and the cost of iterative coverage recovery. For these fixed masks the generator builds an integer histogram of bilinear quarter-pixel samples at every scale. One reverse quantile determines the alpha threshold corresponding to the integrated high-resolution area. A linear remap around that threshold commutes with bilinear filtering. Its slope is the largest that can keep both endpoints in [0,1] without saturation. Colors are normalized by covered area before quantization. The original opacity feeds the next scale. An 8×8 minimum tile keeps the guard band isolated even for grazing rays. A single-sample alpha test still aliases thin geometry. This method controls area drift, without claiming exact subpixel integration.

### Light transport

[Bruneton and Neyret (2012)](https://onlinelibrary.wiley.com/doi/full/10.1111/j.1467-8659.2012.03016.x) separate tree self-shadowing and sky access from stand-scale transport. [Bailey and Mahaffee (2017)](https://baileylab.ucdavis.edu/publications/Bailey_Mahaffee_2017_MST.pdf) discuss the directional projection function $G$ in Beer attenuation. Here the generator deposits triangle area with trilinear weights into a temporary grid, correcting for the mask and trimmed edges. Two-sided leaves project half of their area averaged over the sphere. Closed stems occlude once and use only outward faces. Write $G_z$ for the measured vertical projection divided by the equivalent two-sided area, and $z$ for the cosine of zenith angle. The lowest even polynomial with the measured zenith projection and the exact isotropic mean is

$$G(z)=1/2+(G_z-1/2)(3z^2-1)/2.$$

Seventeen directional sweeps through a 20×20×40 grid sample the upper hemisphere. Attenuation uses Beer transmission with a half step to each voxel centre. The three angular rings mix horizontal rays, rising cube edges and corners, and the zenith. Their weights reproduce the first and third moments under a uniform hemisphere. The mean is available as `sky`. The two horizontal gradient coefficients come from dividing the covariance with transmission by the sampled directional variance. Upright crowns have much greater optical depth along their axes. A linear dependence on $z$ missed most of this effect. The new basis uses $z^3-1/4$, whose hemispheric mean vanishes. The axial coefficient is $4/3$ times the difference between zenith and mean transmission. Leaves store the direction and length of this three-component gradient. Stems retain their surface normals and only the signed axial coefficient. Evaluation costs a cubic polynomial and a dot product.

The volume stores lighting at air and vegetation alike. To estimate lighting at a point on vegetation, spatial interpolation weights scale with cell occupancy. One mean terminal spray supplies support at sparsely occupied crown boundaries. The finest shoots probe at the centroid of each linear basis. Larger patches span several cells and sample at the RMS offsets of their projected alpha mask. All levels reuse the same volume, which is discarded after generation. The fit represents low angular frequencies. There is no attempt to reproduce sharp shadows between individual needles.

The `light` test checks *unconditional* beam access. Summing the projected area of every primitive, weighted by its visible mask and predicted transmission, should give the area of the opaque silhouette seen from the source. The CPU integrates barycentric basis weights over covered texel centres and handles front-facing bark separately. The GPU measures the opaque area through the real sampling and alpha-test path. This tests single-interception energy over the whole crown. It does not test the conditional light at an eye-visible point, which approaches full exposure on exact backscatter and is addressed separately by `botanicsBranch`. It also does not establish accuracy of particular shadows, the scattering phase or multiple scattering.

For the 16 m templates, the test averages six azimuths and all four variants at seven solar elevations per species. Across those 21 bins the original linear fit gave 49.6% relative RMS error, with a worst case of 135% excess energy in overhead spruce. The cubic basis, measured projection anisotropy, bark contribution and occupancy-weighted probes reduced RMS error to 2.7% and the largest discrepancy to 4.9%. This is a comparison to the generated meshes. Silhouette and quadrature precision still depend on raster size and mip filtering.

The `short` test changes all azimuths and elevations and checks a height of 7.33 m and radius of 2.03 m. These dimensions follow a dense Olden hectare in the [crown survey](../crowns). Linear stretching changes a light ray through the tree. For a world transformation $p=Aq$ the ray in template coordinates is $A^{-1}L$ normalized. Using the world direction alone gave 11.9% relative RMS error over 18 bins. `branchRay` brought this to 2.9%. The sky mean remains the template value and can still differ for compressed crowns.

### Bark measurements

D65 colorimetry and vector-plot extraction come from [botanics](../botanics/spectra.py) applied to Kuusk et al. Figs. 6.45, 6.34 and 6.21. Independently, [Juola et al. (2020)](https://silvafennica.fi/pdf/10331) Fig. 3 gives mean bark spectra from two trees per species sampled at several heights. Fig. 4 shows that the red component rises especially strongly from 1 to 4 m in Scots pine. To compare the measured spectra, prepare the botanics cache, then run

```sh
curl -fsSL https://silvafennica.fi/pdf/10331 -o .cache/branches/bark.pdf
pdfimages -f 9 -l 9 -png .cache/branches/bark.pdf .cache/branches/f
python3 -B research/branches/bark.py
```

The script measures curve positions in the published plot. It uses the [CIE 1931 two-degree standard observer](https://cie.co.at/datatable/cie-1931-colour-matching-functions-2-degree-observer) and [D65 illuminant](https://cie.co.at/datatable/cie-standard-illuminant-d65) with the [linear sRGB matrix](https://www.w3.org/TR/css-color-4/#color-conversion-code). Reported values are approximate RGB factors. Color samples at unmeasured wavelengths are held at the nearest endpoint.

| Species | Estonian stem | Finnish stem | Estonian branch |
|---|---|---|---|
| Spruce | .156 .138 .116 | .184 .120 .074 | .129 .079 .043 |
| Scots pine | .218 .136 .087 | .258 .137 .077 | .244 .140 .078 |
| Silver birch | .435 .407 .357 | .423 .346 .246 | .111 .092 .071 |

The Estonian stem and branch factors keep a common source for both materials. The Finnish measurements independently confirm the species ordering and motivate the height trends. Differences in viewing geometry, sample size, bark age, moisture, lichen and region preclude exact agreement. Stem height dependence is an approximation for the reference height. No bark photographs or plot images are stored in the production package.

## Forked, spreading forms

The [Texas A&M account of live oak](https://texastreeid.tfs.tamu.edu/content/treedetails/?id=109)
and [Central Texas tree photographs](https://txheritagetreecare.com/planting-details/escarpment-live-oak/)
show why scaling a straight leader in XY fails. Compare the lower forks, bent
limbs and joined, spreading crown. The Hill Country preset provides low
evergreen, tall hardwood and spreading hardwood forms. These are growth
habits inferred from shape. They are unsuitable for identifying species.

[Strand-based tree modelling](https://www.cs.purdue.edu/cgvlab/www/resources/papers/Li-ToG-2024-tree.pdf)
and [procedural branch constraints](https://pcgworkshop.com/archive/hoetzlein2022aprocedural.pdf)
suggest keeping the trunk and fork structure consistent when simplifying
the outer crown. Here four bent scaffold limbs share twelve terminal clumps.
Each feeds five sprays in one angular sector, attached to its parent's
discrete centreline. The topology and random stream are independent of
resolution. Each coarse tree uses 207 triangles. The full gallery stays
inside the same packing, coverage and primitive budgets as the boreal set.

```sh
make -f Makefile -f research/branches/lab.mk build/branches build/branchesview
build/branches 2 hill-country
mkdir -p .cache/branches
tools/validate build/branchesview hill-country
```

All gallery specimens are scaled to 8 m height and 4.35 m radius for
comparison. The runtime fits the dimensions separately per crown.
