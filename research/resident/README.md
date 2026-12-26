# Atlas startup on the 7840HS

This lab measures wall time, process CPU time and peak resident memory during
startup. The loader keeps the existing offline formats and exact sample values.
Section 5 describes a change to inferred water coverage on two arid tiles. Renderer tests use Vulkan offscreen. Terrain and cover
derive in part from [© Kartverket, CC BY 4.0](../../assets/SOURCES.md).

Build from the project root using the standalone make fragment. The two
`-f` arguments keep lab targets out of the regular renderer build.
The local `.cache/reserved` wrapper and `FLY_JOB=cpu` setting schedule
work on this shared test host. Omit those on a standalone build, and
adapt the optional CPU affinity to your hardware.

```sh
.cache/reserved make -s BUILD=build-resident -f Makefile -f research/resident/lab.mk -j2 \
    build-resident/resident-cost build-resident/resident-runs build-resident/resident-blocks
.cache/reserved taskset -c 14 build-resident/resident-cost 3 1 assets/fjord.efh
env FLY_JOB=cpu .cache/reserved build-resident/resident-runs
.cache/reserved taskset -c 14 build-resident/resident-runs 5 1 assets/fjord.efh
.cache/reserved tools/validate build-resident/resident-blocks
.cache/reserved tools/validate build-resident/resident-blocks 64 32 0 1 assets/fjord.efh
```

The timing CSV columns give stage, elapsed ms, user CPU ms, kernel CPU ms,
minor faults and lifetime peak RSS in KiB. See [Linux getrusage](https://man7.org/linux/man-pages/man2/getrusage.2.html).
Concurrent work can delay wall time even with process affinity set. CPU and
wall time are both useful here. The kernel can reuse file cache between runs.
The tests deliberately leave the machine's global caches and settings alone.
RSS excludes some driver mappings and is process-wide. The separate byte
counts below describe requested application payloads.

## Initial isolation

For a 12,288 × 8,192 sample test, use two rows of the three available source
tiles. The second row repeats the first to stress memory scaling. This is
a load test only. The six final landscapes can have different statistics.

```sh
.cache/reserved taskset -c 14 build-resident/resident-cost 1 3 \
    assets/{fjord,olden,skye,fjord,olden,skye}.efh
```

Initial single run on the 7840HS, with GCC -O3 and one thread on CPU 14.
This isolates CPU stages by holding survey cells throughout the test.
In the renderer the survey data usually expires before lake detection.

| CPU stage | wall ms | CPU ms | minor faults |
|---|---:|---:|---:|
| Terrain | 620.8 | 547.8 | 152,218 |
| Survey read | 131.4 | 120.4 | 16,387 |
| Patch tree | 175.1 | 145.8 | 5,821 |
| Lakes | 300.9 | 266.8 | 27,409 |

## 1. Can sparse water be found without revisiting every pixel several times?

The production rule accepts four-connected cells within three integer
height codes of the **original seed**. Each seed is a flat seven-sample
cross above sea level. A rejected component can still prevent a later
seed from claiming cells, so traversal must preserve row-major seed order.

[Heckbert's scanline seed fill](https://github.com/erich666/GraphicsGems/blob/master/gems/SeedFill.c)
works with segments. [Lemaitre, Hennequin and Lacassagne](https://ppopp20.sigplan.org/details/WPMVP-2020-papers/2/How-to-speed-Connected-Component-Labeling-up-with-SIMD-RLE-algorithms)
discuss vectorizing sparse run extraction. The [GPU CCL review](https://iris.unimore.it/retrieve/a031cde1-6b22-43db-b3c7-45a5a254c791/A_State-of-the-Art_Review_With_Code_About_Connected_Components_Labeling_on_GPUs.pdf)
describes the synchronization and memory tradeoffs of global labeling.
Here a single binary predicate cannot represent all components because
each seed has its own acceptance interval.

The implementation in `engine/lakes.cpp` uses SIMD to test independent groups of
crosses. It visits only set bits in increasing order and rechecks ownership
after every flood. It expands one horizontal run at a time into the rows
above and below. A one-bit visited map survives all floods. A single
append-only list acts as the work queue and final geometry for accepted
runs. Rejection truncates the list, retaining the visited bits. The running
bounds and area give exactly the same body order and sizes as per-cell BFS.

For the mask, take the difference between two clipped prefix sums of the
horizontal [binomial kernel](https://visionbook.mit.edu/blurring_2.html).
Each full interior sample contributes 16 times the vertical weight. The
centre decrement in the engine's kernel is applied once for each covered
sample. This keeps all partial sums in 0–255. It also retains truncated
support at atlas boundaries.

The first version matched every mask byte, body centre, bounds and count
on 2,000 deterministic irregular grids and the three available assets.
The doubled atlas has 1,187,908 accepted cells in 562 bodies and 43,476
runs. The run storage used 768 KiB capacity. Repeated CPU timings on this
atlas were 214.6–233.7 ms for the original detector and 52.8–59.2 ms for
run detection plus 52.9–55.1 ms for dense mask assignment. Allocation and
zeroing 96 MiB of predominantly dry mask still dominate the second step.

## 2. Can dry areas stay off the upload bus?

[Host image copy](https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_host_image_copy.html)
can remove staging on devices supporting the optional Vulkan 1.3 extension.
This experiment instead reduces the payload at its source and works with
the existing 1.3 device features and R8 sampler. First mark rectangular
blocks touched by a run expanded by two samples on each side. Merge
horizontally adjacent active blocks into strips. Every row touched by a
run has one strip containing its full footprint.

The GPU [clears the image](https://docs.vulkan.org/refpages/latest/refpages/source/vkCmdClearColorImage.html)
then receives one [multi-region copy](https://docs.vulkan.org/refpages/latest/refpages/source/vkCmdCopyBufferToImage.html).
There is a [write-after-write barrier](https://docs.vulkan.org/guide/latest/synchronization_examples.html)
between the clear and copy. The final image is still dense for filtering.
This reduces staging memory and transfer volume while keeping device-local
storage and sampler behavior unchanged.

### Block layout and CPU results

The [Zen 4 optimization guide](https://www.amd.com/content/dam/amd/en/documents/processor-tech-docs/software-optimization-guides/57647.zip)
and [GCC CPU dispatch](https://gcc.gnu.org/onlinedocs/gcc/x86-Built-in-Functions.html)
motivate a guarded 32-lane path. On the 7840HS, median CPU time on the
fjord tile for just the seed-mask loop in `scan.cpp` was 6.69 ms SSE2,
5.62 ms AVX-512BW with all six neighbours, 4.06 ms when screening for
horizontal equality first, and 3.71 ms when screening for above-sea-level
heights first as well. Eight interleaved repetitions. The equivalent Skye
times were 6.23, 5.01, 4.17 and 4.00 ms. These timings isolate candidate
mask formation and set-bit iteration, with no flooding. Runtime dispatch
uses the last variant on AVX-512BW where width is a multiple of 32. SSE2
and scalar scanning support irregular widths and other architectures.

The implementation is in [lakes.cpp](../../engine/lakes.cpp) and
[resident_lakes.cpp](../../engine/resident_lakes.cpp).
`uploadLakes(gpu, image, bodies, field)` fills the same R8 resource.
On the RTX the single fjord tile gave these sizes and counts.

| Block size | Transfer bytes | Regions | Median CPU ms to fill and submit |
|---|---:|---:|---:|
| Original dense image | 16,777,216 | 1 | 9.49 |
| 32 × 16 | 728,576 | 422 | 4.37 |
| 64 × 32 | 1,103,872 | 236 | 3.73 |
| 128 × 64 | 1,892,352 | 123 | 4.99 |
| 256 × 128 | 3,964,928 | 54 | 6.08 |

The original row's transfer timing starts with the dense mask already
rasterized. The other rows include rasterization directly into host cached
staging or a normal CPU temporary on an uncached device. Times include
resource allocation and submission. Three runs per size on this system,
so the ranking can vary with driver and load. 64 × 32 balances the
number of copy regions with the peak staging requirement.

The two-row atlas above went from 96 MiB to 4,411,392 B in 1,000 strips.
Isolated process peak RSS changed from 535 MiB to 402 MiB. The latter peak
includes terrain loading and driver initialization. AVX-512BW detection
through completion of all GPU work took 50.02, 42.99 and 41.85 ms wall.
Two initial dense runs for the same atlas took 304.33 and 325.81 ms wall.
They were separate processes under different background loads. The only
strictly comparable quantities across machines are image data, layout and
byte counts.

`resident-blocks 64 32 0 1 assets/fjord.efh` compares the entire image
read back from the GPU with the original CPU mask. The 16,777,216-byte
comparison passed under synchronization validation for fjord on the
RTX 4060 Laptop and Olden on the Radeon 780M. Empty, fully wet, partial
edge and patterned 355 × 267 cases passed on the RTX. Tiny odd-sized
images may have padding at the right edge, so a fully wet synthetic
image can use more staging than a dense one. Atlas widths are multiples
of 4096. Very fragmented synthetic inputs can make run memory large.

## 3. Does a window resize need a new world?

The engine already uses [dynamic rendering](https://docs.vulkan.org/samples/latest/samples/extensions/dynamic_rendering/README.html)
with dynamic scissors and viewports. [Frame-slot fences](https://docs.vulkan.org/samples/latest/samples/performance/wait_idle/README.html)
and the [descriptor update rules](https://docs.vulkan.org/refpages/latest/refpages/source/vkUpdateDescriptorSets.html)
allow reusing its pipelines and descriptor sets after all referenced work
finishes. [Present resource retirement](https://docs.vulkan.org/samples/latest/samples/api/swapchain_recreation/README.html)
stays with the host's swapchain code.

Call `resizeRenderer(renderer, gpu, extent)` after draining both renderer
slots and before recording. The native host already drains when changing
its swapchain extent. Zero or unchanged sizes do nothing. On a change,
[resident_resize.cpp](../../engine/resident_resize.cpp) allocates only
depth, crest depth, HDR, fallback display and the two temporal histories,
plus the mirror and its depth buffer if the rounded mirror extent changed.
It creates all replacement image views before any descriptor changes.
A failure preserves the current renderer. Successful replacement updates
both frame slots and resets temporal sampling and metering. No shader,
asset, probe, shadow, aircraft or terrain work is repeated.

```sh
.cache/reserved make -s BUILD=build-resident -f Makefile -f research/resident/lab.mk -j2 build-resident/resident-resize
.cache/reserved tools/validate build-resident/resident-resize
FLY_GPU=780M .cache/reserved tools/validate build-resident/resident-resize
.cache/reserved taskset -c 14 build-resident/resident-resize 12
```

[The test](../../tests/resident_resize.cpp) uses an offscreen borrowed
image to exercise direct display, then switches the same descriptor slot
back to fallback. It also forces a failure at the last mirror view and
checks the old history and handles. The round trip across five distinct
extents reproduced all 331,776 sample bytes on each GPU under Khronos
synchronization validation. Initial measurement before additional cloud
views were introduced on the RTX, without validation, gave 310.67 ms for
whole renderer construction at 384 × 216. Cumulative requested device
memory including staging was 461.09 MiB in 60 allocations, with 20 queue
submissions. Median time over six upscales to 1920 × 1080 was 4.31 ms,
six downscales to 1366 × 768 took 4.02 ms median. The new image set used
85.00 and 40.07 MiB respectively in eight allocations, no queue submits.
The transition retains old and new targets together until success. A
383 × 215 change from 384 × 216 required only six allocations because
the rounded mirror size was unchanged. These measurements exclude WSI,
the prior fence wait and the next frame.

With cloud rays integrated, two more downsampled views now get replaced.
The rays pass writes them at slots 4 and 5, while land samples slot 21
and reflections sample slot 18. The panorama uses its existing sky input.
With this version both validation runs still matched every sample and
passed forced failure at the last replacement view. Six upscales and six
downscales on RTX took 5.08 ms and 4.74 ms median with maxima of 5.45 ms
and 10.31 ms respectively. The new image set used 91,589,120 B and
43,128,320 B respectively with ten allocations and zero queue submissions.
The eight-allocation case still reuses the rounded mirror image and depth.
The subsequent shore contact pass now rebinds depth at slot 3. Village
surface and shadow passes rebind cloud slot 7, and the shadow depth slot 1
is updated together with the per-frame receiver cache. The RTX Olden test
`resident-resize 0 assets/olden.efh` checks those live bindings under
synchronization validation. It matched every byte after the round trip.

## 4. Where can EFH1 keep the low plane until the high plane arrives?

The file represents one 4,096 × 4,096 grid of unsigned 16-bit heights as
zigzag second differences, compressed with Zstandard. The decompressed
payload stores all low bytes first, then all high bytes. A straightforward
loader allocates compressed input, a 32 MiB residual array, a second 32 MiB
tile for prefix restoration and, for multiple regions, the full atlas.

The [Zstandard streaming API](https://github.com/facebook/zstd/blob/dev/lib/zstd.h)
can retain decoder history, take partial input, and release a chunk before
the end of the frame. The [manual](https://github.com/facebook/zstd/blob/dev/doc/zstd_manual.html)
describes the need to drain a full output buffer at end of input. The
decoder reuses two 128 KiB chunks allocated for overwrite, an 8 KiB
vertical prefix row, and one decompression context across all regions.
The context occupied 2,586,424 B for the three source files in this test.
Decompression history is capped at the complete 32 MiB uncompressed tile.
External encoders declaring larger windows can be rejected.

In [heights.cpp](../../engine/heights.cpp) each 4,096-byte low row goes into
the upper-address half of its own 8,192-byte destination row at the final
atlas stride. When its matching high bytes arrive, the existing modulo
16-bit prefix reconstruction overwrites the same row. At horizontal
coordinate x, prior stores have written the first 2x bytes. Unread low
bytes start at byte 4096 + x. Since x never exceeds 4,096 and each SIMD
group loads before storing, there is no overlap with future input.
The scalar path uses the same order. No decoded tile copy remains.

On Linux x86-64, [resident_pages.hpp](../../engine/resident_pages.hpp)
advises only complete, owned 2 MiB subranges of densely written vectors
before first touch. [Transparent huge page policy](https://docs.kernel.org/admin-guide/mm/transhuge.html)
controls whether this succeeds. Normal pages give identical results.
The rest of the process and system policy stay unchanged. No file-backed
mapping is needed. Truncated files raise regular read or decode errors,
avoiding [faults on mapped pages past end of file](https://man7.org/linux/man-pages/man2/mmap.2.html).

| Mode | Decode path | Wall ms | CPU ms | Minor faults | Peak RSS KiB |
|---:|---|---:|---:|---:|---:|
| 0 | Original eager tiles | 539.75 | 539.31 | 152,220 | 275,724 |
| 1 | Reusable full residual buffer and direct stride | 395.97 | 359.57 | 59,736 | 242,916 |
| 2 | Streaming with ordinary pages | 262.75 | 260.13 | 49,861 | 203,508 |
| 3 | Full residual buffer with page hint | 164.85 | 159.44 | 3,527 | 242,956 |
| 4 | Streaming with page hint | 172.16 | 167.16 | 1,315 | 203,456 |

Single process per row on the two-row proxy atlas. Single fjord medians
over three loads in these modes were 68.70, 64.96, 45.69, 28.33 and
31.35 ms. The production implementation uses streaming with the page
hint. This traded about 7 ms on the two-row trial for a 38.6 MiB lower
peak than the fastest full-buffer trial. A reload retains the previous
atlas until the new decode succeeds, so it transiently holds both.
Page compaction and background CPU load can still stall allocation.
One later six-distinct-file correctness run during heavy load took
505.78 ms with 206.13 ms of kernel CPU time. The table characterizes
the earlier controlled pilot. It gives no worst-case guarantee.

```sh
.cache/reserved make -s BUILD=build-resident -f Makefile -f research/resident/lab.mk -j2 \
    build-resident/resident-decode build-resident/resident-heights build-resident/heights
env FLY_JOB=cpu .cache/reserved build-resident/resident-heights
env FLY_JOB=cpu .cache/reserved build-resident/heights
.cache/reserved taskset -c 14 build-resident/resident-decode 5 0 2 \
    assets/{fjord,olden,skye,dunes}.efh
.cache/reserved taskset -c 14 build-resident/resident-decode 4 1 3 \
    assets/{fjord,olden,skye,fjord,olden,skye}.efh
```

Mode 5 calls the production loader. A repeat count of zero compares every
sample with the eager implementation. The four named assets matched and
the proxy atlas matched all 100,663,296 samples in the prototype. The
[additional test](../../tests/resident_heights.cpp) covers all residual
codes, a frame boundary inside a high row, unknown content lengths,
truncation, invalid checksums and wrong payload sizes. All 67,108,864
samples of a mixed atlas with null sea entries matched. Same-size reload
clears prior cells at null entries, and failed reload preserves all old
data and layout. The scalar build also passed.

## 5. Are all flat basins wet?

[Sossusvlei](https://science.nasa.gov/earth/earth-observatory/namib-sand-sea-149130/)
can flood after heavy rain. The dry-season survey used for this atlas
has 4,194,304 samples of [Sentinel-2 scene class 5](https://custom-scripts.sentinel-hub.com/custom-scripts/sentinel-2/scene-classification/)
and zero samples of water class 6 at 20 m according to the
[regional source audit](../regions/README.md). A classifier alone cannot
rule out every subpixel pool. It is evidence for this survey's dry state
and does not establish a permanent climate rule.

The existing height-only detector found 112 false lakes totalling
72,897 10 m cells, or 7.2897 km², on that tile. A dry survey excludes
interior lake growth. Isolated dry tiles skip the detector. In a mixed
atlas the visited bitset excludes their samples before growth. This also
guards against a neighbouring flood capturing a flat dry tile at a seam.
The small existing blur still spans two cells at a genuine shoreline.
The sea surface remains a separate rendering path.

The Canyon tile has a channel already mapped to sea level. The regional
source audit identified nine spurious elevated components covering 3,868
cells, or 0.3868 km². Within their bounding boxes, none of 1,219 Sentinel
samples at the presumed water levels had positive [normalized difference
water index](https://doi.org/10.1080/01431169608948714). The sensor audit and the existing model of the main channel
support suppressing the elevated components. The solver leaves the
terrain heights and sea-level river untouched.

Running `resident-runs` without arguments checks the 2,000 irregular
grids, both seam orientations and directions, sea and dry metadata and
both actual arid tiles. Each dense elevated-lake mask contains exactly
zero wet bytes. The arid comparison uses the unmodified historical
detector. Normal timing and equality modes premark the same excluded
areas in the reference detector before comparing results.
The AVX-512BW path can then skip the dry input strips entirely. With
the same dense page hint on its visited bitmap this reduced median
detection time from 32.73 to 26.26 ms in five runs. This test substituted
Tafjord for the unfinished tundra tile. All 100,663,296 mask bytes and
446 wet components matched the masked reference. A negative repeat
count times just the detector.

```sh
.cache/reserved taskset -c 14 build-resident/resident-runs -5 3 \
    assets/{skye,olden,canyon,tafjord,fjord,dunes}.efh
```

## 6. Can forest placement retain its source without doubling upload traffic?

The [survey packer](../../tools/cover.hpp) creates independent Zstandard
files for the two Norwegian surveys. Each 4,096 × 4,096 cell array holds
four normalized four-bit channels. Both GPUs expose the required linear
filter, sample and transfer features for [B4G4R4A4_UNORM_PACK16](https://docs.vulkan.org/refpages/latest/refpages/source/VkFormat.html).
An RGBA8 fallback preserves the same values by duplicating each nibble.

The previous two-tile upload copied CPU arrays into a 64 MiB combined
vector, optionally expanded that vector into 128 MiB of RGBA, then copied
all pixels again into one transfer buffer. [Survey::upload](../../engine/survey.cpp)
writes each tile directly into the coherent transfer allocation, in
fjord then Olden order. A single tile covers the entire image. An empty
survey uploads a 1 × 1 neutral texel. The read stage still decodes into
ordinary cacheable CPU memory, using the same page hint as terrain,
and keeps both arrays available for forest placement. Queue submission
and [a single copy](https://docs.vulkan.org/refpages/latest/refpages/source/vkCmdCopyBufferToImage.html)
publish those writes under [the host-to-device synchronization rules](https://docs.vulkan.org/guide/latest/synchronization_examples.html).

Three repeated 2-tile loads per process on RTX, without validation.
The first row pair used native packed textures. The second pair suppressed
the packed feature bits in the test process to exercise the portable path.

| Survey path | Median read ms | Median upload ms | Max upload ms | Peak RSS KiB |
|---|---:|---:|---:|---:|
| Original packed | 101.68 | 79.89 | 87.93 | 349,844 |
| Direct packed | 55.29 | 39.75 | 40.26 | 284,288 |
| Original expanded | 87.19 | 210.54 | 217.74 | 546,484 |
| Direct expanded | 60.11 | 114.74 | 129.07 | 349,860 |

The expanded direct trial had a 135.03 ms first read, including 67.30 ms
of kernel CPU time. Page availability and competing workloads can vary.
The exact temporary CPU vector savings for both tiles are 64 MiB with
packed upload and 192 MiB with expanded upload. The permanent GPU and
CPU cell sizes are unchanged.

```sh
.cache/reserved make -s BUILD=build-resident -f Makefile -f research/resident/lab.mk -j2 \
    build-resident/resident-survey build-resident/resident-cover
.cache/reserved tools/validate build-resident/resident-survey
FLY_GPU=780M .cache/reserved tools/validate build-resident/resident-survey
.cache/reserved taskset -c 14 build-resident/resident-survey 3 0 3
.cache/reserved taskset -c 14 build-resident/resident-survey 3 1 3
```

[The test](../../tests/resident_survey.cpp) adds transfer-source usage only
for verification, reads every byte back, and checks CPU arrays remain
accessible after upload and repeated reads. It covers empty, each single
tile, both tiles in reversed source order and duplicate atlas entries.
All cases passed under synchronization validation on the RTX and 780M,
including the 67,108,864-byte native and 134,217,728-byte fallback images.

### Standalone terrain and its matching cover

The dedicated `Terrain::loadSurvey("path/name.efh")` entry point accepts
one alternate region with fjord climate. It derives `path/name.veg` for
a later `Survey::read`. The two files must refer to the same grid.
The file format has no coordinates, so the shared basename and source
generation workflow identify a pair. This avoids applying registered
fjord roads, villages or satellite pixels to another landscape.
The imported field has a nonempty `surveyPath`. The lane table gets a
complete zero root, since the shader may index any fjord cell.
Normal terrain loading resets the alternate path and retains its
existing region selection. Survey reads evict unavailable tiles, retain
shared cells when possible, and publish changed sources after all
necessary decodes succeed.

```sh
env FLY_JOB=cpu .cache/reserved build-resident/resident-cover \
    assets/tafjord.{efh,veg}
```

The [source-switch test](../../tests/resident_cover.cpp) verified all
16,777,216 Tafjord texels, then exercised reread, missing cover rollback,
reload of standard fjord cells, and finally a dry landscape. The two
file arguments can point to any matching standalone survey pair.

## 7. Can a conservative quadtree reuse border samples?

A 16 × 16 rendered patch at the finest spacing covers four original
sample intervals. The leaf height box includes all 5 × 5 samples,
including the first row or column on the next tile at interior seams.
At the global east and north edges the final sample repeats.
The representation encloses bilinear interpolation at every point.

[Lemire's streaming maximum–minimum filter](https://arxiv.org/abs/cs/0610046)
addresses a moving window with unit stride. [FidelityFX SPD](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/single-pass-downsampler/)
uses tiled reductions for a GPU pyramid of 2 × 2 kernels. Our leaf
kernel has stride four and one sample of overlap, and the CPU directly
consumes the bounds for clearance and frustum selection. A five-row
vertical reduction followed by a horizontal reduction can carry the last
column into the next leaf. This removes the need to clamp each input
index and recompute the entire overlapping column. No GPU readback,
intermediate atlas or additional persistent storage is needed.

[The helper](../../engine/resident_bounds.hpp) does this directly with
scalar operations or AVX-512BW on supported x86. Each wide strip holds 32
vertical minima and maxima. Within a 64-bit lane, two shifts and two
unsigned reductions leave the four-column extrema at its low end. A one-lane
alignment with the next strip supplies the shared fifth column. Packing the
low halves creates eight adjacent ranges. The last strip explicitly takes
its last sample from the next tile or the clamped edge. The original upper
levels use the four child ranges. See the [x86 intrinsics reference](https://www.intel.com/content/www/us/en/docs/intrinsics-guide/index.html).

| Mode | Prototype on a 3 × 2 atlas | Median wall ms |
|---:|---|---:|
| 0 | Original 25 clamped lookups per leaf | 104.76 |
| 1 | Unrolled interior and scalar tail | 90.25 |
| 2 | Shared scalar columns | 74.58 |
| 3 | Wide strips, ordinary pages | 33.41 |
| 5 | Wide strips and wide parents, page hint | 20.44 |
| 6 | Wide strips and scalar parents, page hint | 20.18 |
| 7 | Scalar strips and parents, page hint | 72.95 |
| 8 | Final runtime dispatch and page hint | 24.84 |

Modes 0–3 use four timed rebuilds. The additional parent-vectorization
comparison interleaved two five-run batches for each of modes 5 and 6.
Mode 7 used five runs. We kept scalar four-child parent reduction as
the extra intrinsics had no consistent advantage. Mode 8 is a separate
production run of six builds with a maximum of 25.80 ms. The same
proxy atlas was used throughout. Absolute times vary with competing CPU
work, transparent page availability and memory bandwidth.

```sh
.cache/reserved make -s BUILD=build-resident -f Makefile -f research/resident/lab.mk -j2 \
    build-resident/resident-bounds build-resident/patches build-resident/relief
env FLY_JOB=cpu .cache/reserved build-resident/resident-bounds
env FLY_JOB=cpu .cache/reserved build-resident/resident-bounds 8 0 2 \
    assets/{fjord,olden,skye,dunes}.efh
.cache/reserved taskset -c 14 build-resident/resident-bounds 8 6 3 \
    assets/{fjord,olden,skye,fjord,olden,skye}.efh
env FLY_JOB=cpu .cache/reserved build-resident/patches
.cache/reserved tools/validate build-resident/relief
```

[The differential test](bounds.cpp) matched all 8,388,606 node ranges of the
proxy atlas and all 5,592,404 in the four-region comparison. It also
checked unsigned extremes at internal and outer borders and a 57 × 41
clamped field in scalar and SIMD builds. The existing patch test verified
116,928 mixed-resolution edges. The inclined-plane GPU check had zero
missing samples out of 2,349,024, with peak relative depth error 0.001155111.

## 8. Which allocations are actually live?

[The heap lab](heap.cpp) intercepts the executable's Vulkan allocation,
free, pipeline creation, submit and queue wait calls at link time. It
associates renderer resources with actual memory handles and records
requested allocation sizes after driver alignment. All counts here are
from a test snapshot before compact shadow storage, with shore flora,
cloud views and village structures enabled.

```sh
.cache/reserved make -s BUILD=build-resident -f Makefile -f research/resident/lab.mk -j2 \
    build-resident/resident-heap
.cache/reserved taskset -c 14 build-resident/resident-heap 1920 1080 1 assets/fjord.efh
.cache/reserved taskset -c 14 build-resident/resident-heap 1920 1080 3 \
    assets/{skye,olden}.efh - - assets/{fjord,dunes}.efh
FLY_GPU=780M .cache/reserved taskset -c 14 build-resident/resident-heap 1920 1080 1 assets/fjord.efh
```

Each `memory` row has the group, total allocation count, live count,
live bytes, peak bytes and cumulative allocated bytes. `allocation` rows
give sequence, name, memory type, allocation bytes, start and retirement
in ms since renderer creation, then width and height where known. Zero
retirement means still in use. `cost` rows give operation, count, total
and maximum milliseconds. The heap usage and budget rows are optional
driver estimates from [VK_EXT_memory_budget](https://docs.vulkan.org/refpages/latest/refpages/source/VkPhysicalDeviceMemoryBudgetPropertiesEXT.html).
The OS values are process-wide RSS sampled after each phase. Host-visible
mappings may share backing with system memory, especially on the 780M.
Do not add GPU heap and RSS totals to estimate physical DRAM usage.

| 1920 × 1080 offscreen | RTX single | RTX 3 × 2, two sea tiles | 780M single |
|---|---:|---:|---:|
| Vulkan bytes live after creation | 471,346,112 | 1,808,605,424 | 469,419,744 |
| Live allocations | 53 | 55 | 53 |
| Cumulative requested bytes | 607,806,352 | 2,171,246,384 | 605,879,984 |
| Peak staging and host heap bytes | 33,554,432 | 201,326,592 | 33,554,432 |
| CPU terrain vector capacity, bytes | 33,554,432 | 201,326,592 | 33,554,432 |
| CPU tree vector capacities, bytes | 5,592,404 | 33,554,424 | 5,592,404 |
| Peak process RSS, KiB | 278,884 | 570,840 | 213,524 |
| CPU and GPU renderer startup, ms | 3,176.54 | 921.08 | 1,571.38 |
| Of which pipeline creation, ms | 2,650.65 | 152.74 | 748.19 |

The first setup after shader changes and a subsequent run have different
pipeline cache states. No global shader cache was reset. The mesh was
changing, so this run also included roughly 165 ms for an aircraft
visibility rebake on RTX. Each column represents one run. The counters
separate actual upload and shader compilation costs from frame execution.
The first offscreen frame made no new application memory allocations in
these runs, and after renderer destruction all tracked allocations retired.
The 3 × 2 RTX driver estimate for device-local usage after creation was
1,808,662,528 bytes.

The largest 3 × 2 GPU resources at this point were a 768 MiB directional
shadow texture, 384 MiB climate, 192 MiB heights and 96 MiB lake mask.
The shadow work is documented in [streaming](../streaming/README.md).
The fallback 4-byte display image is already counted. Offscreen tests
exclude swapchain images. Four 1920 × 1080 4-byte surfaces add 31.64 MiB
before driver padding. Actual image count and memory placement depend
on the selected surface and present mode.

### Compact shadow snapshot

After integrating the 32-bit shadow texture, the same offscreen 1080p
test with the Canyon tile added and a single remaining sea placeholder
reported 55 live application allocations on each device. Total requested
bytes were 1,415,847,888 on RTX and 1,414,448,624 on RADV. The shadow
image itself fell to 402,653,184 B on both. All allocations retired at
renderer destruction. That later snapshot included the optional pipeline
diagnostic below, so its process RSS and startup time are separate from
the initial measurement.

## 9. Can terrain reach its texture without a second 192 MiB host allocation?

This section describes an isolated prototype for a future release.
The production upload retains full-size staging in the tested release.

The [Khronos host-image-copy sample](https://docs.vulkan.org/samples/latest/samples/extensions/host_image_copy/README.html)
demonstrates a direct CPU-to-optimal-image path. Importing existing CPU
memory via [VK_EXT_external_memory_host](https://docs.vulkan.org/refpages/latest/refpages/source/VK_EXT_external_memory_host.html)
is another option. Both test GPUs require 4,096-byte alignment for imported
host allocations. The current ordinary vectors carry no such guarantee.
The RTX exposes host image copy directly and reports optimal device access
and identical memory layout for the sampled R16 format. RADV on this 780M
does not advertise that extension.

An alternative is to split the image into consecutive, disjoint rows.
A slot owns a coherent mapped slice and a command buffer with a fence.
After writing a slice, submit its copy while filling the next one.
Only reuse a slice after its own fence signals. The first command buffer
establishes transfer layout. The final image barrier covers preceding
transfer writes on the same queue in submission order. See [Vulkan
synchronization and cache control](https://docs.vulkan.org/spec/latest/chapters/synchronization.html)
and the [fence reuse example](https://docs.vulkan.org/samples/latest/samples/performance/wait_idle/README.html).

[The transfer lab](transfer.cpp) rotates whole-buffer staging, one slot,
two slots and direct host copy in a single process. Each method uploads
the same 192 MiB of height samples. Three runs per technique on a busy
machine with one logical CPU. The timing includes allocation, population,
submission, completion, and staging release. Values are wall median and
maximum, then process CPU median, all in ms.

| Transfer method | RTX median | RTX max | RTX CPU | 780M median | 780M max | 780M CPU |
|---|---:|---:|---:|---:|---:|---:|
| Original full stage | 186.17 | 248.54 | 85.00 | 72.53 | 74.84 | 54.96 |
| One 2 MiB slot | 92.88 | 100.45 | 25.62 | 64.70 | 79.86 | 34.44 |
| One 8 MiB slot | 93.89 | 136.60 | 27.50 | 41.26 | 42.75 | 26.54 |
| Two 2 MiB slots | 74.22 | 88.46 | 25.97 | 35.99 | 44.73 | 34.64 |
| Two 8 MiB slots | 75.20 | 110.31 | 32.96 | 38.60 | 50.19 | 35.98 |
| Direct host copy | 163.65 | 200.42 | 95.00 | — | — | — |

The two small slots gave the lowest elapsed median on both tested
devices. Their staging allocation is 4,177,920 bytes, 85 rows per slot
at atlas width 12,288. This costs 97 submissions during startup. Whole
staging performs a single submission. Timing variance and background
load make small differences between methods inconclusive. The reduction
in peak host-visible allocation is independent of the timing noise.

```sh
.cache/reserved make -s BUILD=build-resident -f Makefile -f research/resident/lab.mk -j2 build-resident/resident-transfer
.cache/reserved tools/validate build-resident/resident-transfer 4 2 0 1 assets/fjord.efh
.cache/reserved taskset -c 14 build-resident/resident-transfer 4 2 3 3 \
    assets/{fjord,olden,skye,fjord,olden,skye}.efh
FLY_GPU=780M .cache/reserved taskset -c 14 build-resident/resident-transfer 4 2 3 3 \
    assets/{fjord,olden,skye,fjord,olden,skye}.efh
```

The parameters are method, slot MiB, repeats, columns and files. Method
0 uses the original full stage, methods 1 and 2 use that many slots,
method 3 uses the optional host extension and method 4 rotates through
supported methods. Zero repeats runs each once with byte readback of
the new paths. All five experimental RTX single-tile configurations
matched 16,777,216 R16 texels under synchronization validation.


On each GPU the two-slot path subsequently passed a complete 3 × 2
readback under synchronization validation, all 100,663,296 R16 pixels.
A private prototype applied the same two-slot scheme to the survey.
Both packed and expanded modes again passed the original byte tests.
Three repeated 64 MiB packed uploads took 12.08 ms median on RTX and
7.25 ms on RADV. The prototype uses engine frame fences, so standalone
executables linking the relief or survey objects would need to link the
frame implementation as well.

## 10. Would a separate application pipeline cache help?

[Khronos pipeline management](https://docs.vulkan.org/samples/latest/samples/performance/pipeline_cache/README.html)
describes saving a driver-specific cache for subsequent use.
[VK_KHR_pipeline_binary](https://docs.vulkan.org/features/latest/features/proposals/VK_KHR_pipeline_binary.html)
also describes explicit per-pipeline binaries and state-dependent keys.
For the current Vulkan 1.3 target the lab tested standard pipeline cache
objects. The [probe](cache.hpp) creates a fresh cache for each actual
pipeline, serializes it in memory, and recreates the same pipeline from
the serialized bytes. It also creates a second copy without a supplied
cache, alternating order across pipelines. It does not write cache files.

```sh
FLY_RESIDENT_CACHE=1 .cache/reserved taskset -c 14 build-resident/resident-heap \
    1920 1080 3 assets/{skye,olden,canyon}.efh - assets/{fjord,dunes}.efh
FLY_GPU=780M FLY_RESIDENT_CACHE=1 .cache/reserved taskset -c 14 build-resident/resident-heap \
    1920 1080 3 assets/{skye,olden,canyon}.efh - assets/{fjord,dunes}.efh
```

| Warm replay totals for 37 pipelines | RTX | 780M |
|---|---:|---:|
| Application cache hits reported | 37 | 37 |
| Serialized bytes | 1,552,330 | 417,816 |
| Serialization and cache recreation ms | 0.362 | 0.976 |
| Creation with restored cache ms | 0.177 | 0.835 |
| Creation with driver-managed reuse ms | 0.199 | 4.731 |

The warm replay driver path was already inexpensive. This one-process
experiment does not measure reuse across application launches or a cold
driver cache. It provides no evidence that maintaining a separate cache
file would materially reduce the observed startup on the RTX. No change
to the production pipeline cache policy was made.
