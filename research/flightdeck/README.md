# Optional flight instruments and controls

The normal camera has no overlay. **F1** opens the keyboard and controller guide, **F2** shows timing, and **F3** shows flight instruments. Each toggles independently. Run with `--controls`, `--stats` or `--hud` to enable them at startup. The live game's F5 screenshot skips the overlay. An offscreen capture can include it.

## What the numbers mean

- **TAS** is speed relative to the wind in knots. **ALT** is aircraft height in the game's sea-level frame. **AGL** is the supplied local clearance. Both heights use feet. The conversions use [1,852 metres per nautical mile](https://www.nist.gov/pml/special-publication-811/nist-guide-si-chapter-5-units-outside-si) and [0.3048 metres per foot](https://www.nist.gov/pml/us-surveyfoot/revised-unit-conversion-factors).
- **HDG** is the horizontal projection of the nose measured clockwise from world north. **BANK** is signed, positive for right wing down. A vertical nose makes both ambiguous, so both show dashes then. **THR** follows the cockpit lever through the engine's spool delay. Synthetic states with no lever supplied use normalized engine power.
- **MODE** gives priority to the caller's short status, such as Paused or Replay. Otherwise it reports airbrake, leveling, cruise, power or glide. The dot shows filtered roll and pitch controls. Pulling back moves it down. The lower rail shows rudder travel. These are control commands after filtering and assistance.
- In live play **FPS** divides the latest up to 60 successful frame intervals by elapsed time. **P99** reports raw frame milliseconds over up to 2,048 samples. The trace runs oldest to newest over the latest 120 intervals. Its midpoint label is the configured target in frames per second, normally 240. A point at fraction `budget / (budget + interval)` from the bottom reaches halfway at the target, one third at half the target, and two thirds at twice the target. Each point averages two adjacent intervals to suppress alternation between the two frame slots. The first uses itself twice. Zero in the packed graph means no data. Even a very long stall retains a mark.
- [Telemetry](../../engine/telemetry.hpp) supplies the history. Live intervals include acquisition waits and do not measure screen scanout. [The recorder](../../engine/recorder.cpp) supplies completed GPU timings during film capture. A still capture has no completed interval yet, so F2 shows dashes.

## Integration and memory

Create one [Flightdeck](../../engine/flightdeck.hpp) per device after creating the renderer. Call `deck.draw(frame, renderer.final, data)` on a fence-complete frame during command recording, after display output and before presentation or readback. The layout reads borrowed inputs during this call. Status accepts up to 32 bytes and the guide footer up to 160 bytes, with truncation if the smallest size cannot fit. Hidden panels return immediately without descriptor writes, barriers or dispatches.

[The compute pass](../../shaders/flightdeck.comp) binds a storage view, a sampled R8 atlas and a slot-specific coherent storage buffer. The output is the direct screen view when enabled, otherwise the renderer's final image. The pass replaces the current slot's image descriptor on every visible draw, including the first fallback after a direct draw or resize. The host selects the typed RGBA8 shader or its formatless read/write variant for native BGRA. Both images contain opaque, display-encoded sRGB values. A compute storage write to compute storage read/write memory dependency keeps both passes in GENERAL layout. The downstream reader or presenter handles its own dependency. See the [Khronos synchronization examples](https://docs.vulkan.org/guide/latest/synchronization_examples.html) and [storage image rules](https://docs.vulkan.org/guide/latest/storage_image_and_texel_buffers.html).

[Layout](../../engine/flightdecklayout.cpp) partitions each panel into disjoint rectangles. A glyph owns its entire advance, including blank edges. Padding, separators and unused label space occupy the remaining rectangles. Long spans split into pieces at most 48 by 64 pixels. This makes one invocation responsible for each touched pixel from load through store. There is no overlap race, extra full-frame copy, change to temporal history or extra scene pass. The [Linebender report on sparse strips](https://linebender.org/blog/tmil-25/) informed this approach. Here the layout already knows all the boundaries, so no binning pass is necessary.

The font consumes 783,360 logical bytes as a 1,024 by 765 R8 image. Each of two mapped slots holds a 160-byte header and up to 4,096 16-byte pieces. Aligned to 256 bytes the stride is 65,792 bytes, giving 131,584 bytes total. Together the image and buffer use 914,944 logical bytes before Vulkan allocation granularity, pipeline storage, descriptors and temporary startup staging. The font lookup table stays on the CPU. Stable help geometry remains at the front of each slot. A cache key includes extent, enabled panels and actual footer contents. A hit rewrites only the live data.

The table uses the [CPU test](../../tests/flightdeck_cpu.cpp) at 1,920 by 1,080. Different numbers and status lengths can change the piece count. Display traffic counts one four-byte read and one four-byte write per covered pixel. This estimate excludes texture fetches, commands, compression and cache effects. It is not a DRAM measurement.

| Visible panels | Pieces | Pixels | Frame area | Active packet bytes | Display bytes |
|---|---:|---:|---:|---:|---:|
| None | 0 | 0 | 0% | 0 | 0 |
| F1 | 1,090 | 677,440 | 32.67% | 17,600 | 5,419,520 |
| F2 | 68 | 32,760 | 1.58% | 1,248 | 262,080 |
| F3 | 137 | 72,624 | 3.50% | 2,352 | 580,992 |
| F2 + F3 | 205 | 105,384 | 5.08% | 3,440 | 843,072 |
| All | 1,295 | 782,824 | 37.75% | 20,880 | 6,262,592 |

## Type and compositing

[Original line and quadratic paths](../../engine/flightdeckpaths.hpp) define a proportional face with tabular digits, a common baseline, snapped stems and rounded joins. It is drawn at 14 discrete cap heights from 7 to 48 pixels. The two largest sizes contain only the fixed help title and instrument characters. All smaller sizes support printable ASCII, the degree sign, copyright mark and middle dot. Other characters fall back to a question mark. There is no external font or runtime resource lookup.

[FreeType on grid fitting](https://freetype.org/freetype2/docs/glyphs/glyphs-2.html), [glyph metrics](https://freetype.org/freetype2/docs/glyphs/glyphs-3.html), [Skia on optical size](https://docs.skia.org/docs/dev/design/raster_tragedy/) and [Levien's bitmap text experiments](https://linebender.org/blog/jit-bitmap-text/) motivated measuring after fitting, tailoring small sizes and reusing bitmaps. [Dear ImGui's dynamic atlas](https://github.com/ocornut/imgui/blob/master/docs/FONTS.md) supports changing character sets. The limited set here can be built once, tallest first, so opening the controls needs no new texture or upload.

A first version took the strongest distance-based coverage at each pixel. This lost area where separately filtered segments met. [Li and colleagues](https://people.csail.mit.edu/tzumao/diffvg/diffvg.pdf) discuss conflation in vector prefiltering. [The implemented rasterizer](../../engine/flightdecktype.cpp) unions the unfiltered stroke interiors first.

1. For a quadratic with endpoints A, B and control C, n equal parametric chords have deviation bounded by `length(A - 2C + B) / (4 n²)`. Choose n using the L1 upper bound to keep chord error below 0.02 px.
2. Split each pixel row at possible horizontal stem boundaries, then at intervals no taller than one eighth of a pixel. At each midpoint, take the exact horizontal cross section of each swept disk segment. Clamp the two tangent positions separately to handle the circular ends.
3. Union the intervals on each slice. Distribute their fractional endpoints into a weighted difference array, take a prefix sum, then quantize once to R8. This retains intersections and keeps the weight of parallel stems stable.

[The reference test](coverage.cpp) independently projects subpixel points onto finite segments, sets a coverage bit per point, unions the masks and counts bits. The reference chord bound is 0.001 px. Odd permutations stratify a power-of-two grid in two dimensions and each projection, following the sampling principles in [PBRT](https://pbr-book.org/4ed/Sampling_and_Reconstruction/Stratified_Sampler) and [Christensen, Kensler and Kilpatrick](https://research.pixar.com/docs/2018.Others.CKK.pdf). Results below compare with 1,024 taps per pixel, using every texel nonzero in either image. Errors are in 8-bit coverage codes. Bias is total signed error divided by total reference coverage.

| Method | Active texels | Bias | RMS | P95 absolute | Peak absolute |
|---|---:|---:|---:|---:|---:|
| Strongest centre-distance estimate | 166,603 | +0.072% | 6.03 | 11 | 106 |
| Swept disk union | 166,802 | +0.010% | 0.99 | 2 | 11 |
| 256-tap reference | 167,396 | −0.002% | 1.12 | 2 | 9 |

At 8 px cap height RMS fell from 12.92 to 1.29 codes. At 18 px it fell from 6.89 to 1.14. The 256 and 1,024 tap comparison indicates the resolution of this numerical check. It evaluates coverage of the authored curves, with no claim about human reading speed.

The shader decodes the scene to linear light, darkens the panel background to 5.2% scene transmission plus a blue-grey tint, composites coverage in linear light and re-encodes to sRGB. This follows [FreeType's discussion of compositing](https://freetype.org/freetype2/docs/hinting/text-rendering-general.html). The lowest nominal text contrast over a white scene is 5.71 to 1 before antialiasing and display quantization. See Microsoft's guidance on [contrast](https://learn.microsoft.com/en-us/xbox/accessibility/xbox-accessibility-guidelines/102) and [text size](https://learn.microsoft.com/en-gb/xbox/accessibility/xbox-accessibility-guidelines/101). At 1080p the target cap heights are 18 px for help, 16 px for labels and 24 px for values. Fit can shrink individual fields. Narrow windows can wrap instruments or stack guide columns. When space runs out F1 takes priority, then a resize hint replaces the guide. Very small windows can show nothing. There is no independent text zoom or full localization.

## Dispatch experiments

The renderer already has compute access to the display image. An extra sparse dispatch can use that access without adding a render pass or requiring color attachment support from the swapchain. The design uses [Vulkan's workgroup limits](https://docs.vulkan.org/spec/latest/chapters/limits.html), [NVIDIA's shader guidance](https://developer.nvidia.com/blog/?p=70243), [AMD's RDNA performance guide](https://gpuopen.com/learn/rdna-performance-guide/) and [AMD's discussion of occupancy](https://gpuopen.com/learn/occupancy-explained/) as starting points. Two measured choices matter here.

1. Launching a single group per piece leaves too little parallel work in the live instruments. An early 1080p 16 by 8 sweep gave the GPU medians below in microseconds on the RTX 4060 Laptop GPU. Each entry used 256 frames. The large help sheet already creates many groups and pays more for redundant lanes. Live panels benefit from splitting their rows across several groups. The production dispatch uses two groups in Y with help, eight otherwise.

| Groups in Y | 1 | 2 | 3 | 4 | 6 | 8 |
|---|---:|---:|---:|---:|---:|---:|
| F2 + F3 | 12.29 | 8.19 | 7.17 | 7.17 | 6.14 | 6.14 |
| All | 25.60 | 23.55 | 23.55 | 24.58 | 25.60 | 27.65 |

At 1440p the same GPU gave 9.22, 8.19 and 8.19 µs for live panels at Y of 2, 4 and 8. With all panels those were 36.86, 37.89 and 41.98 µs. The Radeon 780M at 1080p gave 35.79, 32.42 and 29.14 µs live, then 164.11, 144.27 and 140.91 µs with all three. Two groups when help is up favors the target laptop's discrete GPU. These tuning runs predate the final type and graph changes.

2. With the chosen Y policy, this second sweep used the final type and graph. The 16 by 8 group ties the best median on both workloads while staying within Vulkan's guaranteed 128 invocations per group. Wide groups waste lanes on short text advances.

| Local size | 8×8 | 16×8 | 8×16 | 16×16 | 32×4 | 32×8 |
|---|---:|---:|---:|---:|---:|---:|
| F2 + F3 median µs | 7.17 | 7.17 | 7.17 | 7.17 | 8.19 | 9.22 |
| All median µs | 26.62 | 23.55 | 23.55 | 28.67 | 36.86 | 39.94 |

## Measured costs

Tests on 26 December 2026 used a Ryzen 7 7840HS, RTX 4060 Laptop GPU and integrated Radeon 780M with RADV. Timing commands used CPU 14 under the shared hardware lock. Other work continued on this laptop. GPU values are timestamp differences from the end of a synthetic display dispatch through the overlay, including its memory dependency. CPU values time the call to `draw` including layout, descriptor update and command recording. All times are microseconds as p50 / p95 / p99. The [GPU test](../../tests/flightdeck.cpp) warms 128 iterations per mode, alternates direct and fallback offscreen images, and does no timed readback. A hidden overlay gives a sense of measurement overhead. NVIDIA timestamp steps here were about one microsecond. The figures isolate the overlay and do not predict whole-game refresh rates.

| GPU and size | Frames per mode | Panels | GPU µs | CPU µs |
|---|---:|---|---:|---:|
| RTX 1080p | 512 | Off | 0.00 / 1.02 / 1.02 | 0.03 / 0.11 / 1.19 |
| RTX 1080p | 512 | F1 | 18.43 / 20.48 / 31.74 | 1.28 / 1.79 / 2.28 |
| RTX 1080p | 512 | F2 | 5.12 / 6.14 / 17.06 | 1.96 / 2.75 / 4.40 |
| RTX 1080p | 512 | F3 | 6.14 / 6.14 / 8.19 | 2.29 / 3.43 / 6.42 |
| RTX 1080p | 512 | F2 + F3 | 7.17 / 7.17 / 11.26 | 3.07 / 5.40 / 8.52 |
| RTX 1080p | 512 | All | 23.55 / 25.60 / 249.86 | 2.90 / 5.64 / 8.91 |
| RTX 1440p | 384 | F2 + F3 | 8.19 / 9.22 / 9.22 | 2.16 / 4.36 / 5.19 |
| RTX 1440p | 384 | All | 37.89 / 39.94 / 91.14 | 2.92 / 7.17 / 12.10 |
| 780M 1080p | 192 | F2 + F3 | 29.66 / 35.35 / 38.19 | 2.67 / 6.24 / 9.83 |
| 780M 1080p | 192 | All | 170.72 / 198.42 / 210.48 | 3.29 / 10.82 / 15.66 |

The CPU-only layout test measures batches of 16 calls over 1,024 samples. Median / p95 / p99 were 0.029 / 0.029 / 0.029 µs for cached F1, 0.965 / 1.644 / 1.832 µs for F2 + F3 and 0.979 / 1.647 / 2.486 µs for all panels. In the pinned CPU run, startup atlas generation took 9.62 ms. Including upload and pipeline creation in the three GPU runs took 11.85 to 13.83 ms per device. Driver cache state and the validation layer strongly affect startup cost.

Because the 512-frame run had a long tail, a repeat at 1,536 frames per mode used the final cockpit lever selection and the same benchmark fallback values. F2 + F3 gave 7.17 / 7.17 / 20.48 µs GPU and 1.89 / 3.09 / 5.10 µs CPU. All panels gave 23.55 / 25.60 / 62.46 µs GPU and 1.89 / 3.42 / 9.48 µs CPU. The median held while the tails varied. There is no guarantee of a fixed worst case under system load.

## Verification and reproduction

[The check targets](../../addons/flightdeck.mk) run both the CPU suite and the standard offscreen GPU test. The CPU suite exercises 637 attitudes including vertical flight, conversion factors, command and status precedence, sparse graph samples, glyph coverage, UTF-8 fallback and atlas bounds. All eight toggle combinations at 19 sizes check piece bounds and single pixel ownership. Another 1,650 combinations exercise cache reuse across size changes and long strings. The largest observed packet had 2,081 pieces. Instrumented C++ allocations stayed flat during layout. The CPU suite also passed AddressSanitizer and UndefinedBehaviorSanitizer.

The GPU test compares every pixel against a double-precision CPU compositor over a gradient and white strip. It checks graphs, stick, rudder, text, nominal contrast, opaque alpha, unchanged pixels outside the overlay and identical results when reusing one slot for direct output then capture. Synchronization validation passed at 320×240, 1,281×721 and 3,841×2,161 with typed RGBA. The formatless test used actual BGRA8 storage at 1,920×1,080 and checked its bytes against RGBA8 after channel reordering. The maximum display error was one code in 255. These tests use offscreen images in place of window-system swapchain images. The game capture below also passed synchronization validation.

From the repository root on the shared workstation, build only these targets with the project toolchain. The reservation wrapper controls CPU affinity and serializes hardware use. Outside that setup omit the wrapper, taskset and the FLY_JOB setting.

```bash
mkdir -p .cache/flightdeck
.cache/reserved make -s BUILD=build-flightdeck -j2 -f Makefile -f research/flightdeck/lab.mk \
    build-flightdeck/{flightdeck_cpu,flightdeck,flightdeck_coverage,flightdeck_split,flightdeck_scene,fly}

.cache/reserved taskset -c 14 build-flightdeck/flightdeck_cpu bench
env FLY_JOB=cpu .cache/reserved build-flightdeck/flightdeck_coverage
.cache/reserved tools/validate build-flightdeck/flightdeck 1281 721 0 .cache/flightdeck/verify
.cache/reserved env FLIGHTDECK_TEST_BGRA=1 tools/validate build-flightdeck/flightdeck 1920 1080
.cache/reserved tools/validate build-flightdeck/flightdeck 320 240
.cache/reserved tools/validate build-flightdeck/flightdeck 3841 2161
.cache/reserved taskset -c 14 build-flightdeck/flightdeck 1920 1080 1536
.cache/reserved taskset -c 14 build-flightdeck/flightdeck 2560 1440 384
.cache/reserved taskset -c 14 env FLY_GPU=780M build-flightdeck/flightdeck 1920 1080 192
```

For the sanitizer check, keep the same allocation wrappers used by the normal CPU target.

```bash
.cache/reserved g++ -Iengine -isystem .deps/usr/include -std=c++20 -O1 -g1 \
    -fno-omit-frame-pointer -fsanitize=undefined,address -fno-sanitize-recover=all \
    -Wl,--wrap=_Znwm -Wl,--wrap=_Znam tests/flightdeck_cpu.cpp engine/flightdecklayout.cpp \
    engine/flightdecktype.cpp engine/telemetry.cpp -o .cache/flightdeck/check
env FLY_JOB=cpu .cache/reserved .cache/flightdeck/check
```

The optional BGRA test requires formatless storage reads and writes. The local size sweep needs support for the larger 256-thread candidates. The dispatch wrapper assumes test heights greater than 64 pixels so it can distinguish the synthetic backdrop. It is linked only to the private experiment.

```bash
env FLY_JOB=cpu .cache/reserved research/flightdeck/dispatch build
.cache/reserved taskset -c 14 research/flightdeck/dispatch run 1920 1080 256
for y in 1 2 3 4 6 8
do
    .cache/reserved taskset -c 14 env FLIGHTDECK_SPLIT="$y" build-flightdeck/flightdeck_split 1920 1080 256
done
```

Capture the actual game with the guide and instruments, or use the private offscreen scene for an example of the live graph. The private scene supplies illustrative aircraft controls and times its own two-slot render loop.

```bash
.cache/reserved tools/validate build-flightdeck/fly --mute --single --mount fin --route 1 \
    --capture .cache/flightdeck/wyvern.png --hud --controls --size 1920x1080
.cache/reserved build-flightdeck/flightdeck_scene .cache/flightdeck/scene.png
```

Terrain in the sample views is adapted from [© Kartverket](https://www.kartverket.no/) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Contains modified Copernicus Sentinel data 2018. See [the full asset credits and licences](../../assets/SOURCES.md).
