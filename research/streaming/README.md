# Terrain sunlight on a multi-region atlas

The live [sweep](../../shaders/shadow.comp) and [receivers](../../shaders/shadow.glsl) cache the upper and lower boundaries of mountain shadows. A new sun direction rebuilds the cache. Moving the aircraft, changing cameras or resizing with the sun held fixed needs no new sweep. Existing scene data, descriptors and shader call sites remain in use. The [C++ setup](../../engine/shadow.cpp) reserves one device image without mipmaps or a CPU staging copy. The lab in this directory is optional.

## Device memory

These are [Vulkan image memory requirements](https://docs.vulkan.org/refpages/latest/refpages/source/vkGetImageMemoryRequirements.html) measured on both the RTX 4060 Laptop GPU and the Radeon 780M. The lab creates the images with the game's sampled, storage and transfer-source usage flags, queries the driver, then destroys them without binding memory. This isolates the shadow cache. Each resident test below uses at most one full region.

| Atlas size | Old RGBA16F | Current R32F | Saved |
| --- | ---: | ---: | ---: |
| 4096 × 4096 | 128 MiB | 64 MiB | 64 MiB |
| 12288 × 8192 | 768 MiB | 384 MiB | 384 MiB |

Allocation alignment was 1024 bytes on NVIDIA and 65536 on RADV. The cache uses four bytes per represented texel, including empty cells in the rectangular atlas. On a six-tile rebuild the scan writes 384 MiB of logical payload and reads filtered R16 heights. A 2×2 gathering receiver requests 16 bytes of shadow samples. The previous four-channel filter addressed 32 bytes. Actual DRAM traffic depends on cache lines, locality and compression. The lab does not measure bus traffic.

## What must survive compression

At step i, the highest shadow cast by earlier samples j is the exclusive maximum of `height[j] + j × rise` minus `i × rise`. Applying it to the upper and lower solar limbs gives heights U and L. Water, mist, buildings and aircraft need absolute occlusion heights. Terrain and its reflection need heights relative to their interpolated surface. There are three independent quantities. Looking the height up again on the original lattice changes the answer around cliffs because the sheared lattice interpolates a different set of source texels.

[Reusser's 2026 arbitrary-direction sweeps](https://rreusser.github.io/notebooks/line-sweep-terrain-lighting/) discuss seams, horizon prewarming and angular coverage. [Fritsch et al., HPG 2025](https://www.cg.cs.tu-bs.de/publications/fritsch2025fast) store a compressed multiscale horizon for many possible lighting directions. Here the sun is usually fixed, so the cache stores only the two active limb envelopes. Airborne receivers can query a continuum of altitudes at a single location.

The low 15 bits encode the centre M = (U + L) / 2. Intervals are 0.125 m at and above −64 m and 4 m farther below sea level. Code zero marks an empty ray. The next 7 bits encode r = max(0.125 m, (L − U) / 2) with an affine transform on positive floating-point bit patterns. One centre increment sets a minimum half-width for unresolved penumbrae. The high 10 bits hold signed ground distance d = max(0, h) − M using a four-bit exponent and five-bit fraction with a 0.125 m offset to represent zero. A two-code exponent bias keeps every packed float finite and normal.

One gather reads a 2×2 neighbourhood and decodes each nonlinear channel before bilinear interpolation. Ground callers need d and r. Air callers need M and r. The gather location is the meeting point of four texels to keep sub-texel coordinate quantization from selecting an adjacent footprint. The existing repeat sampler and binding types stay unchanged. See [Khronos storage image matching](https://docs.vulkan.org/guide/latest/storage_image_and_texel_buffers.html), [GLSL gather and bit conversions](https://docs.vulkan.org/glsl/latest/chapters/builtinfunctions.html) and the [Vulkan sampling rules](https://docs.vulkan.org/spec/latest/chapters/textures.html). Device selection checks storage, sampled, linear filtering and transfer-source support for R32 float.

### Controlled encoding experiment

The CPU test in [envelopes.cpp](envelopes.cpp) holds the previous illumination model constant, including its 1 m and 0.7 m receiver offsets and 1.6 m broadening term. On Fjord, 48 ray pairs in nine solar directions produced 192,668 fractional quads. Of these, 135,455 were on land and 73,457 provided accessible airborne penumbrae. Results compare to double-precision interpolated envelopes and use round-to-nearest half conversion on the CPU.

| Encoding | Ground RMS | Worst ground | Air near boundary RMS |
| --- | ---: | ---: | ---: |
| Four half-floats | 0.000008 | 0.000430 | 0.011699 |
| Two absolute fixed-point edges, terrain resampled | 0.011372 | 1.000000 | 0.001060 |
| RGBA8, normalized distance clipped at four radii | 0.009132 | 0.984746 | 0.002213 |
| 15+7+10 bits, logarithmic radius | 0.000687 | 0.027332 | 0.004093 |
| 15+7+10 bits, bit-scaled radius | 0.000584 | 0.030816 | 0.004156 |

An absolute-only representation can reverse visibility completely on cliffs. Interpolating saturated or nonlinear bytes before decoding caused similarly large errors. The last row trades a small loss in relative ground precision for finer centre precision at altitude. This experiment separates packing from the subsequent illumination changes.

## Sweeping and receiving

The live shader assigns one texel to each lane of a 128-invocation workgroup. Each group handles one ray. Two shared banks hold partial maxima. Seven doubling stages finish on bank 1 while the next block writes bank 0 and synchronizes before bank 1 can be reused. All control flow enclosing barriers is uniform across a workgroup. Whole blocks outside the atlas can be skipped because the shear is monotone. An integer shift is rounded before adding the row so all accepted rows form one contiguous interval exactly as long as the minor dimension.

The lab also evaluates two, four and eight consecutive samples per lane, with a register scan followed by a group scan. The subgroup variant compacts active invocation IDs by ballot rank and scans lane maxima with `subgroupExclusiveMax` only if the whole group is a single subgroup. This avoids inferring subgroup lane order from a local index or assuming reconvergence in a divergent loop. The live variant uses no subgroup operations. [NVIDIA's block scan](https://github.com/NVIDIA/cub/blob/main/cub/block/block_scan.cuh), [intrinsics guidance](https://developer.nvidia.com/blog/advanced-api-performance-intrinsics/), the [Vulkan subgroup guide](https://docs.vulkan.org/guide/latest/subgroups.html), [normative rules](https://docs.vulkan.org/spec/latest/chapters/shaders.html) and [reconvergence guide](https://docs.vulkan.org/guide/latest/extensions/VK_KHR_shader_subgroup_uniform_control_flow.html) inform these experiments.

The sun has an angular radius of 0.00465 rad. The former constant offsets are gone. For signed height difference d, an approximately straight ridge across the disc gives a visible fraction of

```
x = clamp(d / r, −1, 1)
coverage = 0.5 + (asin(x) + x sqrt(1 − x²)) / π
```

A constrained odd polynomial about 0.5 uses exact endpoints and dyadic coefficients. The maximum absolute error on 65,537 probes was 0.0016561, with no reversals. The approximation assumes a locally straight horizon across the disc. See [Dozier's topographic horizon treatment](https://ntrs.nasa.gov/api/citations/20220003481/downloads/Dozier.pdf) for the distinction between self-shading and a distant horizon.

The sweep lets submerged terrain cast at its own elevation. Lifting each submerged sample to sea level as a caster clipped distant penumbrae arriving over water. With the new angular model on Fjord, retaining the seafloor reduced sea-level visibility RMS from 0.0447 to 0.00968. A receiver outside the atlas traces back to its padded boundary, gathers one envelope and propagates both solar limbs analytically over open water. The 1.5-cell inset keeps the sheared 2×2 footprint inside the atlas. This assumes a submerged perimeter and no extra offshore blockers. Geographic skyline geometry beyond these fictional islands needs additional terrain.

## Independent light reference

The CPU oracle in [truth.hpp](truth.hpp) extends [Amanatides and Woo grid traversal](https://www.eecs.yorku.ca/~amana/research/grid.pdf) to the diagonal used by our terrain indices. Elevation is affine within each triangle, so the apparent slope from a fixed receiver reaches its maximum at one of the triangle crossings. A second mode treats the original landscape as a continuous bilinear surface. Its elevation along the ray is quadratic, allowing an interior maximum of apparent slope and a tangent limit at contact.

For each meridian through the spherical solar cap, the oracle computes both limiting elevations and integrates visible solid angle vertically by subtracting their sines. A sine substitution smooths the tangent endpoints for a 13-point azimuth quadrature. Every eleventh surface sample is also evaluated at 39 points. Unit tests cover an analytical ridge through the centre of the sun, above and below the disc, airborne and offshore receivers, a ray facing away from the ridge, a diagonal-only maximum, the bilinear tangent and a quadratic interior maximum.

The triangle and bilinear references bracket two useful terrain representations. Rendering can use finer triangles on a bilinear source or coarser geometry depending on distance. The reference uses the full-resolution 10 m terrain grid in a tangent plane. It omits atmospheric refraction, limb darkening, curved-Earth elevation, sub-grid terrain and dynamic objects. Errors below compare direct visibility in this model. They do not measure displayed luminance or photographic fidelity.
