# Directional crown projections

See [hillside crowns](stands.md) for the 64-view atlas, [mixed Norwegian stands](succession.md) for the species map, [moving silhouettes](coverage.md) for pixel coverage and [light through a stand](windows.md) for the Hoven comparison and canopy lighting. The original 32-view experiments follow below.

Each instance keeps its measured height, radius, species, variant and yaw as it crosses the mesh cutoff. At startup the renderer captures the 12 finest branch meshes into a GPU atlas in 32 directions each. An indexed quad then covers the projected crown and trunk. Gaps admit the terrain, water and underlying trees. The shader recomputes sun and sky response for the current weather.

[Bruneton and Neyret, 2012](https://onlinelibrary.wiley.com/doi/full/10.1111/j.1467-8659.2012.03016.x) describe directional depth images for forest rendering. [Epic’s impostor baker](https://dev.epicgames.com/documentation/en-us/unreal-engine/impostor-baker-plugin-in-unreal-engine) describes the cost and quality tradeoffs between nearest views, blended views and parallax. [Reshadable Impostors with LOD, 2025](https://onlinelibrary.wiley.com/doi/10.1111/cgf.70183) addresses filtering material and geometry across scales. The implementation here uses our procedural trees and original shader code. The atlas contains optical parameters, geometry and occupancy. No scene radiance is pre-rendered.

## Construction and cost

* Local coordinates measure horizontal distance in crown radii and height in half-heights from the midpoint of the stem. The camera direction is inverse-scaled and rotated by the instance yaw before selecting a ring. There are 12 equatorial views, 8 at 30°, 4 at −30°, 6 at 60° and both poles. These angles apply in normalized plant coordinates.
* A temporary 2048 × 1280 RG32_UINT target with D16 depth captures one species at a time. Twelve instanced draws and three compute dispatches build the atlas from existing vertex, index and foliage buffers. Scratch images total 26,214,400 logical bytes and are released before play. The compute shader uses 26,632 bytes of shared memory per workgroup and seven storage image bindings.
* Each 64 × 80 tile has a four-pixel guard. A 2 × 2 resolve gives the foliage response gradient in XY, sky access and coverage. Half-resolution detail adds the axial gradient, first-hit depth, bark class and material intensity. Each level averages response only across occupied subpixels. The two RGBA8 textures with four and three mip levels total 13,025,280 logical bytes. Driver allocation alignment is extra.
* [Castaño’s coverage analysis](https://the-witness.net/news/2010/09/computing-alpha-mipmaps/) motivates preserving the occupied fraction rather than the average alpha. Each workgroup inverts a histogram of bilinear samples separately at every level and applies an affine remap. This preserves the threshold through bilinear filtering without an iterative solve. The runtime cutoff stays fixed at one half.
* Above a five-pixel projected radius a second filtered sample gives depth for a one-step parallax offset. Its weight reaches one at eleven pixels. A single filtered sample suffices for smaller projections. Texture gradients come from the undistorted quad before divergence. The shader reconstructs the surface point along the viewing ray for scene depth, aerial perspective and shadows. For the one-sample path depth is an estimate. See [the botanical response](../../botanics/README.md) for optical validation.

## Reproduction

From the repository root, on a Vulkan-capable host with the regular build dependencies, run

```sh
make -s -j2 BUILD=build-branches-lab -f Makefile -f research/branches/atlas/lab.mk build-branches-lab/boughcheck
tools/validate build-branches-lab/boughcheck stats
build-branches-lab/boughcheck gallery
build-branches-lab/boughcheck bench 24
```

The optional programs write PNG files alongside the executable. The gallery rows show the finest mesh, both atlas samples, the single-sample projection and a solid oval used as a geometric control. Its simplified lighting is only for illustration. Statistics compare each species across four variants, three azimuth sweeps, eight elevations from −25° to 88°, two physical sizes and three pixel densities. Area is the ratio of occupied pixels. RMS uses the relative area error per four-variant panel. Y compares the average linear luminance of occupied pixels. IoU is the intersection divided by the union of occupied masks. The standalone benchmark submits a dense synthetic stand at 1920 × 1080 and reports GPU timestamp intervals. The sample estimate weights projected bounding areas before occlusion.

A separate integrated comparison uses the `farm` camera in [the forest inspection program](../../forest/inspection.cpp), ten recorded frames at width 1280. Real terrain is derived from Kartverket under CC BY 4.0 as detailed in [asset attribution](../../../assets/SOURCES.md).

## Measurements

The initial farm A/B on the RTX 4060 Laptop GPU contained 52,392 candidates, 467 near meshes and 36 mesh draws. The solid analytic canopy took 0.265 ms median and 0.267 ms at p95 for the forest pass. The first directional projection took 0.347 and 0.354 ms, respectively. Both used the same placement and camera. This early run preceded the final far-light transfer.

The separate final-material rerun retained all counts and measured 0.332 ms median and 1.278 ms at p95 for the forest pass. The entire GPU frame measured 2.572 and 5.175 ms. At ten frames the p95 captures one slowest sample. Other engine work changed between builds, which limits attribution.

With the final transfer, 7.33 m trees of radius 2.03 m at 12 pixels per metre gave the following agreement with the finest mesh across 24 views. The one-sample path was forced at this size to isolate representation error.

| Species | Oval area ratio | Atlas area ratio, two samples | Oval IoU | Atlas IoU, one sample | Atlas IoU, two samples | Y ratio, two samples |
|---|---:|---:|---:|---:|---:|---:|
| Norway spruce | 1.747 | 0.940 | 0.528 | 0.775 | 0.795 | 1.037 |
| Scots pine | 1.511 | 0.922 | 0.560 | 0.668 | 0.706 | 1.061 |
| Silver birch | 1.440 | 0.928 | 0.603 | 0.718 | 0.742 | 1.005 |

The synthetic stress scene draws 178,955 stems with substantial overdraw. For 6,901 stems the second lookup was active. Weighting by projected footprint gives 1.463 estimated filtered samples per pixel before occlusion. The median GPU time over 24 trials was 2.715 ms, p95 3.130 ms and p99 3.195 ms. Forcing only the first sample gave 2.338, 2.797 and 4.260 ms respectively. With 24 trials p99 is simply the maximum. Atlas creation including pipeline creation took 97.70 ms in the benchmark process, 117.51 ms under validation and 15.01 ms in a warm prototype run. Validation reported no errors. These measurements include driver and hardware variability.

## Limits

Direction changes can expose a different cluster at an angular boundary. A single front depth cannot recover layers hidden behind it. Fine stems can fall below the fixed coverage cutoff. Sparse foliage and the thinnest silhouettes are resolvable only to the base tile resolution. The geometry test measures agreement with the finest procedural mesh. It does not establish accuracy against a field survey or quantify temporal shimmer.
