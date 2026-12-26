# Grass at flight height

The renderer draws opaque curved leaves on selected near-field Norwegian and Skye pasture. The remaining unresolved leaf area is integrated into the measured surface material. A shot of a field at a distance has exactly the same bound material maps, survey coordinates, filtering and weather inputs. This implementation targets 10 m above ground. It is an approximation to a growing canopy, including when a camera approaches walking height.

## Geometry and field measurements

[Responsive real-time grass rendering](https://www.cg.tuwien.ac.at/research/publications/2017/JAHRMANN-2017-RRTG/) uses adaptive blade subdivision. [GPUOpen's 2024 procedural grass example](https://gpuopen.com/learn/mesh_shaders/mesh_shaders-procedural_grass_rendering/) distributes geometry over ground patches and compensates widths for thinning. [EGSR 2025 work on strand rendering](https://sites.cs.ucsb.edu/~lingqi/publications/paper_egsr25_hairlod.pdf) addresses the differing roles of optical density and strand counts. Here a portable Vulkan compute dispatch writes compact records for a single indexed draw. No mesh-shader extension, geometry shader or per-blade buffer allocation is required.

[Measurements of 568 perennial ryegrass genotypes](https://www.field-crops.org/assets/pdf/product54969770a161a.pdf) report blade widths 2.41–4.01 mm and lengths 6.44–14.57 cm. [Käch et al., Tillerbox, Grassland Science in Europe 29, pp. 605–607](https://www.europeangrassland.org/fileadmin/documents/Infos/Printed_Matter/Proceedings/EGF2024.pdf#page=638) measured 3,600–4,600 basal shoots per square metre in managed stands. These studies bound the model. Species and cut dates of the individual flight meadows are unknown. [Experiments and models of reproductive development](https://www.nzgajournal.org.nz/index.php/ProNZGA/article/download/2442/2070/3835) found substantial differences between grazing regimes. We allow a sparse upper layer of reproductive stalks with a maximum occurrence of 12% of the visible representatives. This is a seasonal assumption.

### Below pixel scale

At 4,000 shoots/m² the area within a 60 m radius would support over 45 million shoots on fully grass-covered ground. The offline tool instead grows a periodic 2.5 × 2.5 m stand of 25,000 shoots in `tools/regional-sward.hpp`. It projects 100,000 tapered leaves as circular arcs cut into twelve segments each. Older leaves arch farther out and droop. The optical support is a 4,096² height buffer at 0.610 mm spacing. It gathers the topmost visible leaves, their normals, age and the intervening ground. A height histogram of actual lamina area gives the leaf area above each hit.

The [canopy extinction model](https://www.frames.gov/documents/catalog/spa/nikolov_zeller_2003.pdf#page=5) uses the spherical leaf-angle approximation G = 0.5. We integrate exp(−G L / μ) against 2μ over 32 sky elevations. The measured stand generated LAI 4.41762, 8.185% directly visible ground and hemispherical ground transmittance 4.650%. The assumed lower-face response is half the front and a single diffuse scattering term uses a 5.5% pasture albedo. These are aggregate visible-light approximations. The resulting moments reweight the [ground and pasture scans](../regions/README.md#pasture). Four-by-four subcells first integrate to the scan spacing. The existing box mips then store premultiplied slope, relative luminance and chromatic variation. Clipped channel counts were 386 of 1,398,100 for the pasture layer, with the largest mean-light drift 0.002604 over all mips. The 2,281,467 byte compressed material grew by 72,843 bytes. The two-layer device representation remains 2,796,200 bytes. Rebuild with `tools/regions grass`.

The fine mip offset accounts for the second moments of a bilinear reconstruction tent and a box pixel. Matching P²/6 to the pixel's W²/12 requires P = W/√2. The broader foliage layer and the explicit geometry share the same 256 m wrapped gust phase, surface-relative motion and quadratic drag law as the land renderer.

### Resolved shoots

* CPU selection queries at most a small square of native terrain posts. High flight, open water and arid islands emit no commands. The radius is 18–60 m depending on the pixel focal length. Worlds with no eligible regions skip creation entirely.
* A GPU workgroup covers a 2.5 × 2.5 m patch. Four evaluations of the production erosion surface support the identical two SW–NE triangles used by the terrain mesh. Camera-relative offsets keep fractional metres separate from the atlas coordinates. The random sequence is keyed by island-local quarter-cell and progressive sample rank. Placement is independent of the order in which workgroups complete.
* Projected solid angle varies as max(N·V, 0.13) / distance². The numerator floor retains silhouettes at grazing angles. The signed distance from the eye to each supporting plane bounds the candidate count. A gradual taper suppresses new ranks and a second taper ends the outer annulus. At most 4,096 representative shoots per patch are evaluated. A capacity guard clamps the indirect count on exceptionally folded terrain. In that case the subset can depend on dispatch order. We observed no saturation in the test passes.
* The same land survey, meadow parcels, Skye vegetation index, water, road and village masks control growth. Shorter plants approach clearings. Mature height, azimuth and bend vary per plant. Each root supports four seven-vertex tapered strips, one of which can become a flowering stalk. One extra triangle projects directional contact shade beyond the surrounding canopy. This approximates the shadow of a group. It cannot resolve mutual blade shadows or the exact shape of a spikelet.
* The projected width combines a natural 2.4–4.0 mm lamina with a 1.5-pixel unresolved bundle, capped at 32 mm. A square-root width ratio attenuates contrast as independent neighbours merge. Normals, illumination, transmitted tint, the shared Ross–Thick field response, terrain, cloud and aircraft shadowing and the atmospheric lookup supply radiance and axial depth. The material and explicit geometry share the same scan. They can diverge under steep angles where the sensor sees the side of a stand.

## Measurements

`make build/tufts && tools/validate build/tufts` checks the CPU selector, both frame slots, the actual GPU producer and the reconstructed terrain contacts. The test copies the compact draw records only in the offline probe. The game has no per-frame readback. A 1920 × 1080 validation run covered 139,811 roots over six Olden poses at 0.3–32 m above ground. Comparing emitted heights, after removing Earth drop, to double-precision `erosion::ground` gave maximum disagreement 0.0042 mm on this plot. This is a numerical agreement test on a gently sloping low-altitude meadow. It does not measure uncertainty in the survey or demonstrate the same error everywhere. Changing the finest terrain spacing or morph radius requires updating the placement pass as well.

One 32-byte command header and up to 98,303 records of 32 bytes occupy 3 MiB per frame. Two frames plus a 126-byte immutable index buffer are allocated. Every active frame uploads a 20-byte indirect command. The first 10 m probe produced 24,510 roots, 784,320 record bytes and 514,710 triangles including contact shade. Rejected high-altitude views perform no dispatch or draw. CPU selection across 100,000 alternating 10 and 300 m views took 179–204 ns per call on the Ryzen 7 7840HS.

The timed trajectory starts over the managed Olden meadow at local XY (5380, 4040), height 4.625 m plus clearance, and moves by (8, 12, 0.5)t m for t from 0 to 1. Heading moves from 35° to 40°, bank is −3° sin(4πt), vertical field of view 52°, sun 238°/40°, terrain density 168 and clouds off. The paired stage markers bracket placement before land shading and drawing after the rocks. RTX 4060 Laptop GPU, 1920 × 1080, 45 warmups then 210 frames. The table gives milliseconds at p50 / p95 / p99, with other workloads present. Values include the clearance masks, the geometry and projected shade. The final row adds the preintegrated canopy and the shorter shadow over it.

| Height and pitch | Placement | Draw |
|---|---|---|
| 10 m, −5° | .0379 / .0399 / .0707 | .0666 / .0696 / .0707 |
| 10 m, −29° | .0451 / .0492 / .8817 | .1188 / .1229 / .1556 |
| 10 m, −80° | .0655 / .0727 / .1116 | .1731 / .2089 / .2150 |
| 1.6 m, −24° | .1270 / .1516 / .1925 | .2591 / .2877 / .3154 |
| 10 m, −29° with canopy | .0532 / .6424 / 1.4602 | .1311 / .1393 / .2683 |

The long-tail jumps also occur in independent GPU stages. Individual medians should not be summed to infer a frame-rate guarantee. A blended shadow pass measured .200 ms draw median at −29° and .453 ms at 1.6 m. The single indexed draw removed the extra blend and draw. At 1280 × 720, −29°, the first sparse build changed 2.29% of the lower 480 rows by more than two display codes relative to unmodified ground. After adjusting density, curvature, shadows and angular filtering that fraction was 13.08% from 11,962 roots and 47,848 blade or stalk strips. The change in mean green was +0.17/255. At 1.6 m it was 70.72%, and at 0.3 m it was 85.60%. These are display-space differences before the new canopy texture. They include contact shadows and filtering and do not give geometric occlusion fractions.

### Independent resolution check

For a research-only numerical comparison we used [Irish Grass Clover Dataset, VistaMilk](https://doi.org/10.5281/zenodo.14191859) from Albert, Saadeldin, Narayanan and colleagues. The archive README specifies [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/legalcode). The photographs remain local. No material map, model, asset or reference image from this archive is distributed or used by the game. The two 5472 × 3648 files DJI_0330 and DJI_0358 have XMP relative altitude 10.00 m, pitch −90°, zero roll and EXIF focal length equivalent to 28 mm. They represent different paddocks, dry matter 300 and 1,385 kg/ha respectively. The second value is a cut yield. Relative altitude can differ from actual height above vegetation.

At the same nominal 10 m clearance, the renderer used 1824 × 1216, vertical field of view 2 atan(12 / 28), heading 0°, pitch −90°, shutter 1/200 s and 4 m/s wind. One output cell corresponds to about 7.05 mm. We compared the central 1024 × 768 cells with the reference's corresponding three-by-three sensor averages. For each 32 × 32 local patch we divided display luminance by the local mean, measured RMS residuals from disjoint 2 × 2 block means, applied the same procedure to the next coarser scale, and took the median across patches. This removes exposure differences to first order and compares spatial resolution. Observations are different fields and cameras. They cannot establish pixel-wise correspondence or absolute colour accuracy.

| Normalized residual RMS | 7.05 mm | 14.1 mm | 28.2 mm | 56.4 mm |
|---|---|---|---|---|
| Irish paddock 28B | .1663 | .1193 | .0808 | .0518 |
| Irish paddock 29A | .2056 | .1489 | .1071 | .0709 |
| Olden clear, original scan only, 16 samples | .0672 | .0725 | .0650 | .0572 |
| Explicit leaves, 16 samples | .0956 | .0908 | .0717 | .0552 |
| Explicit leaves and preintegrated stand, 16 samples | .1270 | .1256 | .1003 | .0742 |
| Final clear, 16 samples | .1477 | .1400 | .1079 | .0789 |
| Final overcast, 16 samples | .1044 | .1004 | .0808 | .0624 |
| Final clear, first sample | .2337 | .1642 | .1140 | .0813 |

The first sample contains fine aliasing. After temporal filtering the clear field still undershoots the finest measured band while the 56 mm band is slightly strong. An 83.35 m/s oblique flyover with 1/320 s exposure, −26° pitch and 10 m/s wind gave a one-cell response of .0602 at the 24th frame, up from .0302 with the original scan alone. Its cell footprint varies over the frame, so it cannot be compared directly to the nadir reference.
