# Terrain sunlight on a multi-region atlas

The live [sweep](../../shaders/shadow.comp) and [receivers](../../shaders/shadow.glsl) cache the upper and lower boundaries of mountain shadows. A new sun direction rebuilds the cache. Moving the aircraft, changing cameras or resizing with the sun held fixed needs no new sweep. Existing scene data, descriptors and shader call sites remain in use. The [C++ setup](../../engine/shadow.cpp) reserves one device image without mipmaps or a CPU staging copy. The lab in this directory is optional.

The six-region shadow image saves **384 MiB** on both target GPUs. In two paired RTX studies the final scan reduced median rebuild time by 16–18% relative to the earlier compact scan. Far terrain reads got faster than RGBA16F. Coherent near-ground and airborne reads cost more. The [visibility tests](#regional-comparisons) measure how much of the sun is visible in the terrain model. They also report the incident-light regression on Skye.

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

`decodeShadowBounds(q, centre, radius)` takes the raw red-channel bits in gather order and returns four pairs of values in metres. Any bilinear blend lies inside the four-corner range. The [cockpit lighting pass](../../shaders/cockpit_flood.glsl) uses the minimum of centre − radius and maximum of centre + radius over every touched patch to classify wholly dark or bright cabins. Partial coverage falls back to the full receiver.

### Controlled encoding experiment

The CPU test in [envelopes.cpp](envelopes.cpp) holds the previous illumination model constant, including its 1 m and 0.7 m receiver offsets and 1.6 m broadening term. On Fjord, 48 ray pairs in nine solar directions produced 192,668 fractional quads. Of these, 135,454 were on land and 73,457 provided accessible airborne penumbrae. Results compare to double-precision interpolated envelopes and use round-to-nearest half conversion on the CPU.

| Encoding | Ground RMS | Worst ground | Air near boundary RMS |
| --- | ---: | ---: | ---: |
| Four half-floats | 0.000008 | 0.000430 | 0.011699 |
| Two absolute fixed-point edges, terrain resampled | 0.011372 | 1.000000 | 0.001060 |
| RGBA8, normalized distance clipped at four radii | 0.009132 | 0.984746 | 0.002213 |
| 15+7+10 bits, logarithmic radius | 0.000687 | 0.027332 | 0.004093 |
| 15+7+10 bits, bit-scaled radius | 0.000584 | 0.030816 | 0.004156 |

An absolute-only representation can reverse visibility completely on cliffs. Interpolating saturated or nonlinear bytes before decoding caused similarly large errors. The last row trades a small loss in relative ground precision for finer centre precision at altitude. This experiment separates packing from the subsequent illumination changes.

## Sweeping and receiving

The live shader assigns one texel to each lane of a 128-invocation workgroup. Each group handles one ray. Two shared banks hold 128 pairs of limb heights each. Whole blocks outside the atlas can be skipped because the shear is monotone. An integer shift is rounded before adding the row so all accepted rows form one contiguous interval exactly as long as the minor dimension.

The initial bank stores one height pair per lane. Three radix-4 steps build suffix maxima of lengths 4, 16 and 64 ending at each lane, clipped at the left edge. For lane i, the intervals ending at i − 1 and i − 65 cover all earlier lanes. Lanes 63 and 127 give the block maximum for the next block's carry. This consumes four workgroup barriers including the initial one. The prior binary reduction consumed eight. Stages finish on bank 1 while the next block writes bank 0 and synchronizes before bank 1 can be reused. All control flow enclosing barriers is uniform across a workgroup.

This is a workgroup-local application of [parallel prefix scan](https://developer.nvidia.com/gpugems/gpugems3/part-vi-gpu-computing/chapter-39-parallel-prefix-sum-scan-cuda). [Smith, Levien and Owens](https://escholarship.org/uc/item/0bk9z4bt) address scheduling dependencies for larger, device-wide scans. Our independent rays require no inter-workgroup ordering. [AMD's discussion of shared memory and synchronization](https://gpuopen.com/learn/optimizing-gpu-occupancy-resource-usage-large-thread-groups/) and [NVIDIA's discussion of shared memory broadcasts](https://docs.nvidia.com/cuda/archive/13.4.2/cuda-c-best-practices-guide/index.html) motivated varying workgroup sizes and reads per stage. The [GLSL unroll hint](https://github.com/KhronosGroup/GLSL/blob/main/extensions/ext/GL_EXT_control_flow_attributes.txt) changes compilation of the three fixed steps on some drivers. The result remains correct if the driver keeps the loop.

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

### Regional comparisons

The RTX capture uses nine (heading, elevation) pairs in degrees, (1, 1), (25, 7), (45, 13), (67, 7), (90, 25), (135, 13), (175, 19), (−110, 24) and (263, 70). A repeatable random sequence supplies 2048 interior points and 2048 exterior points per direction per terrain. The land reference also measures visibility weighted by the positive cosine between the surface normal and the centre of the sun, labelled incident below. Interior airborne targets are log-uniform from 1 to 512 m above triangle terrain. Water targets lie at sea level. The offshore stratum has equal numbers at sea level and at log-uniform heights from 1 to 1024 m, 20 m to 20.49 km beyond one of the four sides.

The entries show RMS before → after against the **triangle** and spherical-cap reference. Each region is tested on its own. Its outside domain contains open water. The comparison uses the point-sampled terrain visibility query. The camera-dependent pixel filter in the main land pass is a separate stage. The six [journey regions](../../engine/journey.cpp) are pooled by sample count. Tafjord is a separate holdout. These captures include the revised coastal bathymetry and the staged Tundra height field.

| Region | Land | Incident | Air | Water | Offshore |
| --- | ---: | ---: | ---: | ---: | ---: |
| Fjord | .11219 → .08800 | .01093 → .01016 | .03481 → .01854 | .05493 → .00965 | .20850 → .00195 |
| Olden | .11754 → .08689 | .01257 → .01154 | .03566 → .02094 | .05456 → .00817 | .19834 → .00191 |
| Skye | .09185 → .05732 | .00323 → .00398 | .02657 → .02064 | .05328 → .01390 | .09501 → .00439 |
| Dunes | .09690 → .05500 | .00503 → .00413 | .02674 → .01355 | .06059 → .00835 | .12099 → .00245 |
| Canyon | .14291 → .11454 | .01862 → .01518 | .04427 → .02815 | .04749 → .00526 | .15070 → .00232 |
| Tundra | .10455 → .07995 | .00942 → .00766 | .02821 → .02127 | .04637 → .00385 | .16197 → .00202 |
| Pooled by sample count | .11390 → .08475 | .01162 → .01000 | .03387 → .02096 | .05308 → .00977 | .16094 → .00265 |
| Count | 69,705 | 69,705 | 69,705 | 40,887 | 110,592 |
| Tafjord holdout | .11581 → .08886 | .01032 → .01013 | .04166 → .02946 | .05330 → .00768 | .21247 → .00202 |

The lab's height checksums in table order were `48c3059c`, `6b6255ec`, `e9569761`, `3ba9e9de`, `21422d45`, `8efafcef` and `6df040ab`. They fingerprint decoded heights, so repacking the files without changing heights gives the same values.

In the continuous **bilinear** cross-check the pooled values were .11152 → .08147 on land, .01058 → .00912 incident, .03272 → .02024 in the air, .05308 → .00977 over water and .16094 → .00266 offshore. Nine of the recorded airborne points were below that surface and were excluded. The RMS difference between 13- and 39-slice quadratures was at most 0.000084 in any of these runs, with a maximum individual difference of 0.002664. This checks only the quadrature resolution on those probes.

Skye had a small regression in incident RMS. At individual points an unresolved ridge or a steep local slope can still reverse visibility completely. Canyon had the largest land RMS. A tilted-horizon experiment estimated cross-slope from the same four samples. In an earlier test with Tafjord in place of Tundra, it changed triangle incident RMS from .01039 to .01027 at the cost of extra centre decoding and gradient arithmetic.

A second check uses a 96 × 96 synthetic island with a 96 m ridge. The live GPU receivers were tested on both sweep axes in both directions, with azimuth offsets of −11°, 0° and 11°, and the solar centre above, on or below the ridge. Across 36 land, 72 interior air or water and 72 offshore comparisons, maximum absolute errors on llvmpipe, NVIDIA and RADV were 0.00231, 0.000001 and 0.00795 respectively. The opposite coast remained fully illuminated.

The [seam test](seams.cpp) samples the two rows and three columns of the journey atlas. Skye, Olden and Canyon occupy the first row. Tundra, Fjord and Dunes occupy the second. The outer three rings of each terrain reached a maximum of −112 m. Each cropped strip is 257 cells across and spans the full 12288 or 8192 cells along that axis. Both cardinal directions at elevations of 1°, 3° and 15° sample receivers immediately behind each join. The entire apparent solar disc stays within the cropped width for these probes. On RTX, 491 of 960 water probes and 474 of 960 airborne probes had less than half the solar disc visible in the reference. RMS was 0.00331 on water and 0.00397 at 80 m, with worst cases of 0.0375 and 0.0620. The Vulkan test uses only one strip at a time.

### Stability across moving terrain samples

The [alternate receivers](lean.glsl) test whether the next vertex's angular clearance better describes a sunlit segment. One variant switches at a positive leading clearance. Another blends according to the visible fraction at that vertex. Both lowered pooled raw land visibility RMS, but their effect on incident light depended on terrain representation.

| Receiver | Triangle visibility RMS | Triangle incident RMS | Bilinear incident RMS | Crossing RMS | Crossing peak |
| --- | ---: | ---: | ---: | ---: | ---: |
| Current | .08475 | .010004 | .009123 | .000532 | .0382 |
| Switch | .06401 | .009970 | .009259 | .091712 | 1.0000 |
| Blend | .06404 | .009850 | .009126 | .093383 | 1.0000 |

The last two columns measure the change in visibility between two samples on the same sweep line, either side of a projected cell boundary. They use 51,875 dry Fjord pairs separated by 19.53 mm along the major axis on RTX. At 625 mm, the three RMS differences were .01804, .09251 and .09413. The live interpolation converges as spacing shrinks. Both alternatives can jump from full sun to full shade even at the smaller spacing. They exceeded a 5% change in 1.25% and 1.55% of the narrow pairs. Both GPUs recorded zero such pairs in the live variant. A steep shadow boundary can still produce a large physical change farther apart. This test isolates spatial jumps along the sweep axis.

## Timing

The lab rebuilds a 4096² Fjord shadow image for nine different sun directions and runs four isolated receiver passes, each writing 1920 × 1080 R32F pixels. Near and far ground sample 0.125 and 1.5 cells per pixel. Air samples 0.5 cells per pixel at 600–654 m. Coast samples 0.75 cells per pixel with two thirds of the image beyond the atlas. Timestamps include the command barriers per pass. The CPU measurement covers command recording for the sweep and its transitions. The GPU clock query and CPU timer overhead are common to both variants.

Each section had eight warmups. The following RTX 4060 Laptop GPU measurements use 180 trials per variant. The second run reverses the order. This initial comparison used the seven-stage binary scan in the R32F column. The four-barrier improvement is isolated below. The CPU and GPU shared the host with other workloads. Measurements used the project's hardware reservation on logical CPUs 14 and 15 with validation disabled.

| Stage, milliseconds | RGBA16F p50 / p95 / p99 | R32F p50 / p95 / p99 | Reverse order p50, old → new |
| --- | ---: | ---: | ---: |
| Sun rebuild | 1.1728 / 2.0691 / 2.7255 | 0.7137 / 0.7885 / 0.8016 | 1.1371 → 0.7140 |
| Near ground | 0.0388 / 0.0461 / 0.2644 | 0.0399 / 0.0430 / 0.0433 | 0.0376 → 0.0391 |
| Far ground | 0.1434 / 0.3000 / 0.3430 | 0.0819 / 0.0922 / 0.0983 | 0.1495 → 0.0788 |
| Air | 0.0369 / 0.0451 / 0.2202 | 0.0492 / 0.0512 / 0.0891 | 0.0358 → 0.0502 |
| Coast | 0.0348 / 0.0430 / 0.3297 | 0.0573 / 0.0676 / 0.0676 | 0.0348 → 0.0563 |
| CPU record | 0.0068 / 0.0130 / 0.0349 | 0.0067 / 0.0132 / 0.0167 | 0.0089 → 0.0064 |

The worst RTX sweep in the first order was 3.044 ms before and 0.832 ms after. In reverse order, coast p99 reached 0.383 and 0.481 ms respectively. The two cold resource plus pipeline calls per variant were 2.42 and 2.33 ms for RGBA16F and 1.51 and 1.62 ms for R32F, subject to existing driver caches. These samples do not establish end-to-end startup speed.

The 780M used 45 trials in each order. Sweep medians were 3.75 → 1.60 ms and 3.23 → 3.04 ms. Far ground medians were 0.685 → 0.407 ms and 0.766 → 0.464 ms. Receiver arithmetic is more expensive for coherent sampling. In reverse order the air median grew from 0.203 to 0.242 ms and near ground from 0.135 to 0.186 ms. Variation with order was material. A fixed sky avoids the entire rebuild, so sweep speedups apply to sun changes.

During the algorithm search, four samples per lane with a packed scan gave a 0.97 ms RTX median. Two per lane with a subgroup gave 0.515 ms but a 0.930 ms p95. One per lane with a 128-wide portable scan gave 0.600 ms and 0.653 ms p95 in that search. The 256-wide variant reached 0.768 ms. The final implementation uses the portable form for its tail behaviour and portability. Absolute timings varied across runs.

In another RTX run, a rearranged bit decode and merged offshore branch preserved the ground outputs over 884,736 probes and differed by at most .000001 in air. Its near and far medians were 36.9 and 79.9 µs, compared with 37.3 and 81.9 µs in the live shader. Air and coast grew from 45.1 and 55.3 µs to 47.1 and 57.3 µs. An early exit for four saturated corners cost 38.7 and 82.9 µs on near and far ground. These small and mixed results favoured retaining the simpler shared receiver.

### Radix-4 sweep

The final study compares three 128-lane schedules on the same R32F image. Each batch dispatches three schedules in a rotated order, then reverses it. We averaged the two measurements for each schedule in a batch. There were nine warmup batches and 108 timed batches covering nine sun directions. The RTX compiler used 26, 22 and 26 registers respectively. RADV reported 16 VGPRs and 128 SGPRs for each.

| Schedule | RTX p50 / p95 / p99 ms | 780M p50 / p95 / p99 ms |
| --- | ---: | ---: |
| Binary | .760 / .879 / .900 | 1.550 / 1.689 / 1.751 |
| Binary with unroll hint | .670 / .771 / 1.258 | 1.555 / 1.706 / 1.724 |
| Radix-4 with unroll hint | .630 / .747 / .984 | 1.545 / 1.686 / 1.801 |

The last schedule was faster than the first in 107 of 108 paired RTX batches and 53 of 108 on the 780M. The median of paired time ratios was .837 and 1.001, respectively. RTX p99 was higher than the original binary scan in this run. The two [binary controls](schedules.py) and the final shader matched every bit across 2,229,779 texels on each of llvmpipe, RTX and 780M. The inputs include a 273 × 139 field, a 23 × 4096 field and both full-length atlas strips.

Repeating after rebuilding the shared shaders reproduced the candidate SPIR-V byte for byte. The RTX median changed from .708 to .579 ms, p95 from 1.504 to 1.056 ms and p99 from 1.892 to 1.759 ms. Radix-4 was faster in 103 of 108 batches with a median time ratio of .821. The 780M ratio was 1.002. These observations support an RTX median reduction and show no clear 780M improvement.

The final RTX forward and reverse runs against RGBA16F measured .650 and .686 ms R32F rebuild medians over 180 trials each. Far sampling took .082 and .083 ms, compared with .154 and .151 ms on RGBA16F. The old rebuild medians of 1.930 and 2.524 ms suffered heavy desktop contention. The paired schedule results above are the more reliable guide to the last change.

### Register use in the full land shader

The [compiler probe](stats.cpp) uses [VK_KHR_pipeline_executable_properties](https://docs.vulkan.org/refpages/latest/refpages/source/VK_KHR_pipeline_executable_properties.html) on a separate device with a matching compute layout. [Executable statistics](https://docs.vulkan.org/refpages/latest/refpages/source/vkGetPipelineExecutableStatisticsKHR.html) are driver-specific. No scene images or command dispatches are needed. The game and timestamp tests leave statistics capture disabled.

The [water receiver](../../shaders/water.glsl) can calculate terrain visibility immediately after finding the grid position, before the wave and reflection code. The same three factors are multiplied in the same order. Measurements on 26 December 2026 used NVIDIA 595.112.07 (0x94dc01c0) and RADV Mesa 25.2.8-0ubuntu0.24.04.5 (0x06402008). The first comparison used the 13:16 UTC land shader.

| Driver and land shader statistic | Inline at beam evaluation | Early terrain visibility |
| --- | ---: | ---: |
| RTX 4060 Laptop registers | 72 | 64 |
| RTX binary bytes | 129,280 | 129,408 |
| Radeon 780M VGPRs | 80 | 80 |
| Radeon 780M SGPRs | 128 | 128 |
| Radeon 780M spilled VGPRs or SGPRs | 0 | 0 |

The [adjacent dispatch test](pairs.cpp) compiles both water orderings against the same source snapshot. It uses a fixed rendered scene per pose and alternates ABBA BAAB batches and their inverse after four warmup batches. Each dispatch includes its normal compute barrier. Both variants use R32F. All 8,294,400 display bytes per pose matched on each GPU at 1920 × 1080. The same check passed with Vulkan validation at 640 × 360. Byte equality here concerns the displayed output of this test, so sub-quantization differences in intermediate radiance can go undetected.

| Fjord camera altitude | RTX p50 ms, 180 per variant | RTX mean ms | 780M p50 ms, 48 per variant |
| --- | ---: | ---: | ---: |
| 59 m | .529 → .509 | .997 → 1.035 | 1.324 → 1.322 |
| 432 m | .744 → .644 | 1.254 → 1.157 | 1.375 → 1.374 |
| 1400 m | 1.217 → 1.142 | 1.361 → 1.307 | 1.443 → 1.445 |

The RTX was sharing the desktop. At 59 m its p95 grew from 2.432 to 2.757 ms. The timing spread and the higher first-pose mean limit claims about speedups. These land-only measurements cannot establish a full-frame FPS improvement.

The compiler allocates registers across the entire land shader. The terrain and shoreline code changed during integration. On the 13:37 UTC snapshot both orderings used 72 RTX registers. At 13:38 UTC, after geology and erosion changes, the inline evaluation used 72 and the early evaluation 80. The 780M used 96 VGPRs and 128 SGPRs with zero spills for both orderings in the latter snapshot. An isolated register reduction can disappear or reverse after independent work elsewhere in the shader.

On the 13:38 snapshot the three 1080p RTX p50 times for inline → early were .580 → .616, .915 → 1.135 and .950 → .850 ms over 144 dispatches per variant. All output bytes still matched. Profiling twelve placements across four snapshots found that grouping the original terrain and beam statements immediately after the wave normal used 64, 72, 72 and 72 RTX registers. The corresponding early ordering used 64, 72, 80 and 80. The grouped candidate failed the strict equality check on the 13:47 snapshot, differing in 2 of 921,600 display bytes in the first pose. It remains a private experiment. No stable whole-shader performance gain from the water reorder is established.

The [whole renderer run](../../tests/cost.cpp) flew the same Fjord route four times at 1920 × 1080 with a fixed sun. There were 24 warmups followed by 180 measured frames per run. The two outer runs used the RGBA16F control, the two inner runs R32F with the earlier binary scan. Setup includes terrain load and every pipeline. The first GPU pass rebuilds the shadow cache. The subsequent fixed-sun frames skip the sweep.

| RTX run | Setup ms | First sweep ms | Land p50 ms | Full GPU p50 ms | Full GPU p95 ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| RGBA16F | 647 | 1.827 | 1.170 | 3.607 | 5.306 |
| R32F | 556 | .677 | 1.180 | 3.580 | 5.146 |
| R32F | 603 | .679 | .891 | 3.456 | 5.729 |
| RGBA16F | 540 | 2.661 | 1.627 | 4.294 | 6.535 |

The first sweep was faster in both compact runs. The large difference between two unchanged control runs limits the interpretation of total setup and steady-state timing.

## Regression checks

The [production test](../../tests/shadow.cpp) checks 2,336,078 triples across a submerged shelf and intersecting ridges at nine headings, plus no repeated dispatch for an unchanged sun. A [stale-data test](../../tests/discipline-coverage.cpp) compared the same solar direction after two different prior sweeps. It found zero changed values out of 3,670,016 on each of llvmpipe, RTX 4060 Laptop and Radeon 780M. All three passed [format checks](../../tests/discipline-caps.cpp) and Vulkan validation. The separate CPU `coverage` test reconstructs the historical floating-point range check. In 240 test layouts it found 549 unassigned cells. The integer window already present in the baseline and retained in the new shader had no escapes.

The [source-set test](coverage.cpp) replaces each numeric maximum with a union of input lane IDs. For all 128 output lanes it checks that the result contains exactly the preceding lanes. The carry must contain all 128. This detects a dropped contributor even if all numeric test fixtures would have hidden it behind a taller ridge.

The lab clears the target to an invalid payload before a sweep and compares to a serial double-precision recurrence. Thin 12288 × 47 and 39 × 8192 strips exercise full atlas ray lengths in both directions. All 1,794,048 inspected payloads were finite and normal on each of the three drivers. On RTX, centre error above −64 m peaked at 0.102 m and 0.106 m in the respective tests. Error includes texture filtering and arithmetic differences along with storage quantization.

## Reproduction

Run these commands in Bash at the project root after preparing normal engine dependencies and terrain assets. In a shared development session, use the project's CPU and hardware reservations around each command. A standalone checkout needs no special wrapper.

```sh
make -s -j2 -f Makefile -f research/streaming/lab.mk -f research/discipline/lab.mk \
    BUILD=build-streaming build-streaming/streaming build-streaming/envelopes \
    build-streaming/coverage build-streaming/sun-disc build-streaming/cells build-streaming/seams \
    build-streaming/receivers build-streaming/stats \
    build-streaming/shadow build-streaming/discipline-coverage build-streaming/discipline-caps
build-streaming/coverage
build-streaming/sun-disc
build-streaming/envelopes assets/fjord.efh 48
tools/validate build-streaming/shadow
tools/validate build-streaming/discipline-coverage --gpu
tools/validate build-streaming/discipline-caps
tools/validate build-streaming/streaming verify
tools/validate build-streaming/streaming scans
build-streaming/streaming scans assets/fjord.efh 108
tools/validate build-streaming/streaming long
tools/validate build-streaming/streaming smoke
build-streaming/streaming memory
tundra=assets/tundra.efh
test -r "$tundra" || tundra=.cache/regions/tundra.efh
tools/validate build-streaming/seams verify assets/{skye,olden,canyon}.efh "$tundra" assets/{fjord,dunes}.efh
build-streaming/streaming pair assets/fjord.efh 180
build-streaming/streaming reverse assets/fjord.efh 180
build-streaming/streaming cost assets/fjord.efh 63
tools/validate build-streaming/receivers continuity synthetic
tools/validate build-streaming/receivers continuity assets/fjord.efh
build-streaming/receivers cost assets/fjord.efh 63
```

Set `FLY_GPU` to a device-name substring for a particular GPU. The bounded software validation used `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json LP_NUM_THREADS=2 FLY_GPU=llvmpipe`. For the full renderer comparison use the private control target. It links the same renderer objects with the earlier shadow format, compiles all of its affected shader consumers against the [baseline](baseline/) and reuses the other shader binaries.

```sh
make -s -j2 -f Makefile -f research/streaming/control.mk BUILD=build-streaming-live \
    build-streaming-live/cost build-streaming-live/control/cost build-streaming-live/pairs
build-streaming-live/control/cost 1920 180 24 1
build-streaming-live/cost 1920 180 24 1
```

The control adapts cabin bounds to the two older RGBA16F edge channels and uses the original point-sample ground query for the land pass. The following commands isolate the water reorder. The compiler script uses `spirv-dis` and `spirv-val`. It expects a single descriptor set, and reflects offsets and spans of scalar, vector and nested structure push constants. The optional `7-c` variant moves cloud visibility as well.

```sh
b=build-streaming-live
python3 research/streaming/layout.py "$b" 7-{base,w,n,c,site,wave,normal,dot,flat,late,split,short,full}
cmp "$b/shaders/land.comp.spv" "$b/land-7-w/shaders/land.comp.spv"
tools/validate python3 research/streaming/profile.py build-streaming/stats \
    "$b"/land-7-*/shaders/land.comp.spv
tools/validate "$b/pairs" "$b"/land-7-{base,w}/shaders/land.comp.spv 0
"$b/pairs" "$b"/land-7-{base,w}/shaders/land.comp.spv 45
```

Use `7-n` in place of `7-w` to test the grouped candidate. The comparison stops on any differing display byte.

For physical comparisons keep the captured terrain and the reference input identical. The lab rejects mismatched height data. `stock` labels the older RGBA16F solution and `proposed` labels the active R32F shader. The optional `cells` and `receivers` executables accept the same capture and reference commands for the receiver experiments. Use the same executable for capture and comparison.

```sh
mkdir -p .cache/streaming
tundra=assets/tundra.efh
test -r "$tundra" || tundra=.cache/regions/tundra.efh
for region in fjord olden skye dunes canyon tundra tafjord
do
    terrain=assets/$region.efh
    test "$region" != tundra || terrain=$tundra
    sample=.cache/streaming/$region.bin
    build-streaming/receivers capture "$terrain" "$sample"
    build-streaming/receivers physical "$terrain" "$sample" 2048 > "$sample.tri"
    build-streaming/receivers bilinear "$terrain" "$sample" 2048 > "$sample.bilin"
done
python3 research/streaming/summary.py .cache/streaming/{fjord,olden,skye,dunes,canyon,tundra}.bin.tri
python3 research/streaming/summary.py .cache/streaming/{fjord,olden,skye,dunes,canyon,tundra}.bin.bilin
```

## Terrain credits

Fjord, Olden and Tafjord use modified Norwegian terrain data © [Kartverket](https://www.kartverket.no/) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See [world data provenance](../../assets/SOURCES.md). Skye and Dunes use modified NASA JPL NASADEM Merged DEM Global 1 arc second V001, 2020, with processing and full credits in the [regional terrain notes](../regions/README.md). Canyon uses USGS 3DEP elevation. Contains modified Copernicus Sentinel data (2026). These are fictionalized game islands.

Tundra uses modified [ÍslandsDEM v1.0](https://ftp.natt.is/gisdata/raster/IslandsDEMv1.0_10x10m_isn93_zmasl.tif), © Náttúrufræðistofnun (Icelandic Institute of Natural History), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). See the [agency's open data terms](https://www.natt.is/en/node/3867) and the regional notes above.
