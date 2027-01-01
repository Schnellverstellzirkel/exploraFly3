# Vulkan frame correctness

This is an isolated renderer audit. The optional targets in [lab.mk](lab.mk) have no dependencies from the normal build. The production owners integrated the shadow coverage correction and the C++ owner declarations. All shaders used by these tests are compiled ahead of time. The display checks run offscreen.

## Deterministic shadow coverage

The old sheared sweep in [shadow.comp](../../shaders/shadow.comp) admitted a row if its floating-point position `b = row + slope * i` passed two comparisons against `-0.5` and `height - 0.5`. The two bounds have different floating-point precision. For a 1° sun heading and step 888 the shear is approximately −15.500098. Row 15 falls just below the lower boundary. Row 4111 rounds up to 4095.5 and fails the upper test. Both map to row 15 modulo 4096, so one texel receives no write. A prior value can survive a sun change.

Choose the interval using a single integer offset `k = floor(slope * i + 0.5)`. The valid rows satisfy `0 <= row + k < height`. Every such contiguous interval contains exactly one representative of each row modulo height. The shader keeps its floating coordinate for filtering and evaluates the bounds as an unsigned integer comparison. This avoids an image clear, a second dispatch and any new storage.

[The CPU test](../../tests/discipline-coverage.cpp) inspects both endpoints for every major-axis step at all 360 integral headings. It models separate multiply/add and a contracted operation with a single rounding. The missing counts below describe the old floating-point test. The integer intervals were entirely inside the dispatch for all cases.

| Atlas | Columns per arithmetic model | Missing, separate | Missing, contracted |
| --- | ---: | ---: | ---: |
| 1024 × 760 | 321,120 | 8 | 6 |
| 4096 × 4096 | 1,474,560 | 132 | 160 |
| 12288 × 8192 | 3,686,400 | 1,040 | 1,200 |

The GPU test sweeps a flat 100 m surface at the same final sun angle following two different known complete sweeps. On llvmpipe and RTX 4060 Laptop the prior shader left upper heights of 92.875 m and 78.250 m at texel (15, 7) in the two runs. The corrected shader gave identical output across all 3,670,016 texels. The existing shadow accuracy test passed with 2,336,078 pairs on each device. Peak errors measured 0.2501 m on llvmpipe, 0.2625 m on the Radeon 780M and 0.2887 m on the RTX. These omissions are sparse and concentrated near a survey edge. They do not explain broad landscape differences.

The RTX 4060 Laptop timestamp test alternated 0° and 1° headings on the same 4096 × 896 synthetic terrain with 16 warmup and 128 measured single-frame submissions per run. Each number includes the atlas transitions. No validation layer was enabled for timings. A static sun uses a cached atlas in the renderer.

| Run | Median ms | p95 ms | p99 ms | Maximum ms |
| --- | ---: | ---: | ---: | ---: |
| Prior A | 0.2457 | 0.2917 | 0.2990 | 0.2990 |
| Integer A | 0.2199 | 0.2243 | 0.2324 | 0.2704 |
| Integer B | 0.2197 | 0.2244 | 0.2254 | 0.2315 |
| Prior B | 0.2460 | 0.2486 | 0.2923 | 0.3005 |

The change reduced the median by about 0.026 ms in this particular sweep. Clock variation, shared workstation load and the short run limit generalization. No whole-game frame rate follows from this microbenchmark.

## Resource ownership

Deleting the copy constructor alone leaves the implicit copy assignment operator available under [C++ class.copy.assign](https://eel.is/c++draft/class.copy.assign). The original direct owners `Gpu`, `Buffer`, `Image`, `Pass`, `Mip`, `Frame` and `Host` could all be assigned. This also allowed assigning the aggregate `Frames` and `Renderer`. Such an assignment would duplicate ownership of Vulkan handles. The review found no active call site doing so. [The owner check](../../tests/discipline-caps.cpp) measures C++ type traits without copying real resources.

Declare the GPU before all objects that borrow its device or command pool. For offscreen submission, declare the frames last so their destructors can retire submitted work first, including during exception unwinding. For a window, declare `HostDrain` after the renderer, its owning pointer and every buffer used by pending frames. Complete all uses before replacing the renderer or resources.

## Synchronization and formats

[The Vulkan synchronization examples](https://docs.vulkan.org/guide/latest/synchronization_examples.html) distinguish execution ordering from visibility of writes. Here the queue is single-producer, and `Image::use` records state at command recording time. The contract is ordered, one-time submission of recorded commands. The tracker cannot roll back a discarded recording. A frame waits for its own fence before reusing its mapped uniform range, patch instances, meter readback and descriptor sets. The renderer updates only the current slot before binding the final pass. [vkUpdateDescriptorSets](https://docs.vulkan.org/refpages/latest/refpages/source/vkUpdateDescriptorSets.html) describes when updates invalidate a command buffer.

The window path acquires per frame slot, signals completion per swapchain image and waits on the matching presentation fence when available. It waits at compute for direct storage output and transfer for the copy/blit path. [Khronos on swapchain semaphore reuse](https://docs.vulkan.org/guide/latest/swapchain_semaphore_reuse.html) explains why the presentation wait semaphore follows the acquired image. On platforms without presentation fences, the queue-idle teardown fallback has a known limitation in unextended Vulkan. These tests do not exercise a compositor, live resize or a real swapchain.

The [Vulkan limits table](https://docs.vulkan.org/spec/latest/chapters/limits.html) allows a Vulkan 1.3 implementation with only 128 invocations per compute group, 128 along X, four storage images per stage, and sixteen samplers or sampled images per stage. The renderer uses 256-wide shadow workgroups, 16 × 16 wave filtering, nineteen combined image samplers in the landscape pass, and five simultaneous storage images for wave and cloud reduction. [Mandatory format support](https://docs.vulkan.org/spec/latest/chapters/formats.html) also leaves support for linearly filtered R16 UNORM and RGBA32 float, and attachment use of D32 float, device-dependent. A portable startup check should test these capabilities along with active atlas extents. The optional device test checks optimal tiling and actual usage combinations with [vkGetPhysicalDeviceImageFormatProperties](https://docs.vulkan.org/refpages/latest/refpages/source/vkGetPhysicalDeviceImageFormatProperties.html). It uses the one-tile 1080p configuration. Advertised dimensions do not guarantee sufficient free memory for every atlas size.

The [static check](spirv.py) uses [SPIRV-Tools](https://github.com/KhronosGroup/SPIRV-Tools) to validate the application modules against the Vulkan 1.2 shader target. It reads the unstripped disassembly to compare named member offsets in `SceneBlock`, `Lens` and `GridFrame` with C++ `offsetof` values. For print, temporal resolve, F4 recording, playback and the optional overlay it follows the actual output binding to the storage image type. The RGBA variants specify `Rgba8`, while the BGRA-capable variants use `Unknown` with formatless write access. Only the overlay asks for formatless reads. The checks cover member offsets and output access, leaving broader type and array-layout verification to future work. See the [shader layout guide](https://docs.vulkan.org/guide/latest/shader_memory_layout.html) and the [Vulkan SPIR-V environment](https://docs.vulkan.org/spec/latest/appendices/spirvenv.html).

## Offscreen checks

The test now exercises both the regular camera and F4. Two additional
eight-frame F4 sequences cover the aligned lens guide at 1920 × 1080 and
playback on a 267 × 1083 target. Each includes a capture followed by a
borrowed display in the same slot. The table below describes the original
regular-camera test.

[The screen test](../../tests/discipline-screen.cpp) records a 137 × 83 HDR sequence with alternating camera movement, opaque terrain, a negative-depth body and a rotor sentinel. It runs once with serialized RGBA captures and twice with two frame slots. Each pipelined 32-frame sequence performed 22 direct writes, 24 temporal resolves, 24 automatic histogram measurements, explicit captures and mismatched-extent fallbacks. One sequence used native-format BGRA storage and one used RGBA. Byte comparisons normalize the storage channel order. The test checks every alpha byte and compares each pixel to the serialized run on the same device. The ordinary storage images used as borrowed views have explicit readback-to-compute barriers.

| Device | Usage probes | Max 2D extent | RGBA bytes equal | BGRA bytes equal | Stale texels after fix |
| --- | ---: | ---: | ---: | ---: | ---: |
| llvmpipe LLVM 20.1.2 | 18/18 | 16384 | 1,455,488 | 1,455,488 | 0 |
| Radeon 780M RADV | 18/18 | 16384 | 1,455,488 | 1,455,488 | 0 |
| RTX 4060 Laptop | 18/18 | 32768 | 1,455,488 | 1,455,488 | 0 |

All reported Vulkan 1.4 and 64-bit queue timestamps. The application requests Vulkan 1.3. All nine owner checks passed after the declarations changed. The software baseline also passed the existing readback test over 6,224,052 bytes and the existing temporal resolve test with a 1/255 maximum trail. These checks use the workspace Khronos validation layer 1.3.275 and synchronization validation. The layer checks API usage, while the paired readbacks catch logical differences that it cannot see. [Validation overview](https://docs.vulkan.org/guide/latest/validation_overview.html) and [timestamp query semantics](https://docs.vulkan.org/refpages/latest/refpages/source/vkCmdWriteTimestamp2.html) describe coverage and timing limitations.

The [scene replay](../../tests/discipline-scene.cpp) exercises the actual renderer over adapted fjord terrain [© Kartverket, CC BY 4.0](../../assets/SOURCES.md). It alternates external, cockpit and fin views, sun and cloud settings, high and low altitude, automatic exposure, temporal resolve and exact surface masks at 321 × 181. After a serialized 24-frame sequence the same renderer executes the sequence again with two frames in flight and timestamps. Both physical GPUs matched their own serialized output over all 5,577,696 bytes. The highest timestamp count was 13 of 24. A GNU linker wrapper observed a peak of 21 bindings per set, 19 combined samplers and five storage images per stage. These are measurements of the active pipelines and can change with new passes. The software driver ran the smaller focused tests only.

## Reproduction

Run these from the project root on the shared Linux host. The extra makefile is opt-in. The `discipline-spirv` target requires Python 3, `spirv-val` and `spirv-dis`. A negative control changing the expected mirror lens offset from 176 to 100 was detected. The local reservation wrapper controls build and GPU scheduling. On a standalone machine the wrapper can be omitted. Specify the installed ICD paths for that system.

```bash
.cache/reserved make -s -j2 -f Makefile -f research/discipline/lab.mk BUILD=build-discipline \
  build-discipline/discipline-{caps,coverage,screen,scene} \
  build-discipline/{readback,optics_gpu,shadow} discipline-spirv
build-discipline/discipline-caps --owners
env FLY_JOB=cpu .cache/reserved build-discipline/discipline-coverage
for driver in lvp radeon nvidia; do
  icd=/usr/share/vulkan/icd.d/${driver}_icd.json
  for test in discipline-caps discipline-screen readback optics_gpu shadow; do
    .cache/reserved env VK_DRIVER_FILES="$icd" LP_NUM_THREADS=2 \
      tools/validate build-discipline/"$test"
  done
  .cache/reserved env VK_DRIVER_FILES="$icd" LP_NUM_THREADS=2 \
    tools/validate build-discipline/discipline-coverage --gpu
  if [[ $driver != lvp ]]; then
    .cache/reserved env VK_DRIVER_FILES="$icd" tools/validate build-discipline/discipline-scene
  fi
done
.cache/reserved env FLY_GPU=NVIDIA build-discipline/discipline-coverage --time
```

The numerical model deliberately prints old floating-point omissions even after the shader is fixed. It fails only if the new interval no longer fits the dispatch. The `--gpu` test exercises the compiled production shader and fails if any prior-frame dependence remains.

## Aircraft markings on partially covered pixels

On the Radeon 780M, the 24-frame scene check at `118a3ce` could
disagree even across successive *serial* runs. In a reproduction with
the meter and temporal history disabled, tracing opaque RGBA16F before
postprocessing isolated 72 changing samples on the fuselage over four
runs. Marking each material and replaying the positions showed no
changes in the position, the depth or the derivatives of the continuous
local position. Replacing the markings with flat colour was stable.

The fuselage code selected the forward number, rear lettering or no ink
*before* differentiating the label coordinates. With a distant aircraft
a single fragment quad can straddle these branches, or either sign of
the side used to reflect the lettering. [The GLSL derivative rules](https://docs.vulkan.org/glsl/latest/chapters/builtinfunctions.html#derivative-functions)
leave derivatives in nonuniform flow undefined. Requesting the fine
derivative inside the same branches did not fix the issue.

Take both derivatives in local metres before choosing a chart. Apply
the chart's linear map to each, using the side of the current fragment.
Keep the existing elliptical integration and the same number of texture
reads. No shader interlock or postprocess changes are needed. Repeating
the debug runs with the original camera, with history off, and with
translucency and mist disabled gave zero changing opaque samples.
After removing the probes, three runs of the unmodified
`tools/validate build/discipline-scene` agreed on all 5,577,696 output
bytes per run. Each comparison is within one device and driver.
