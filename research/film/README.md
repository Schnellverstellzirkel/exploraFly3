# Offline flight capture

This exporter reads the game's final RGBA8 GPU image and mixes the same game's
aircraft and airflow audio. It runs without a window, sound device, music track,
or desktop capture. There are no calls to the encoder from live rendering.
The camera and aircraft state remain the caller's responsibility.

## Integration

Link `$(BUILD)/engine/film.o` only to an offline target. Ubuntu 24.04's
`ffmpeg` executable is needed at export time. Development headers for libav
are unnecessary. A caller already using the offscreen renderer can do this
after the fence for each frame has signalled.

```cpp
fly::Film film(path, size.width, size.height, 60, 1, {.threads = 2});
fly::Sound sound;
for (unsigned i = 0; i < count; ++i) {
    // At t = i/60, retrieve this slot's pose, camera and complete readback.
    auto snapshot = readyFrame(i);
    auto block = film.pcm();
    sound.render(snapshot.sound, block.data(), int(block.size() / 2));
    film.frame(snapshot.rgba);
}
film.finish();
```

The same loop can use `film.capture(count, video, audio)`. The first callback
takes the zero-based frame number and returns a stable `const void *` mapping.
The second takes that frame number and an interleaved stereo `std::span<float>`.
The mapping remains owned by the caller and can be reused on the next callback.
The helper calls `finish()` once. The complete ring-buffer example in
[tests/film.cpp](../../tests/film.cpp) submits two GPU frames, keeps one
observation per slot, and consumes each image only after its fence.
In the [game exporter](../../engine/recorder.cpp) each slot holds a
[strip of observations](../sound/listening.md#one-sound-timeline-for-all-film-rates)
at the physics rate, preserving the sound of fast manoeuvres at any video rate.

The destination extension chooses the format. Use even dimensions such as
1280×720 or 1920×1080 for MP4. The MKV path also accepts odd dimensions.
Pass a sixth argument `{.threads = 2, .nvenc = true}` for optional hardware
H.264. The default software path uses libx264. The video thread count controls
the codec, while input decoding, filtering and audio use one worker each.
The child inherits the invoking process's CPU affinity. For a strict CPU
budget, set affinity externally as done in the tests.

## Clock and fidelity

- Frame rate is the integer fraction N/D. Frame i starts at iD/N. Its
  48,000 Hz stereo PCM boundaries are independently rounded to the nearest
  sample, with ties rounded up. An integer remainder accumulates the phase
  without an ever-growing product. At 60 Hz this gives 800 pairs per frame.
  At 60000/1001 Hz it alternates between 800 and 801 pairs with no drift.
  All samples must be finite.
- MP4 uses H.264 High, 8-bit 4:2:0 and stereo AAC at 192 kbit/s. A seekable
  output enables `+faststart`. The movie timescale is 48,000 to retain sample
  boundaries in the edit list. The video track ticks at N so each frame lasts
  D ticks. AAC has priming and tail padding. Players should use the edit list
  and duration. Decoding the entire elementary stream may yield extra samples
  after the logical end. See [Apple's AAC explanation](https://developer.apple.com/documentation/quicktime-file-format/background_aac_encoding)
  and the [FFmpeg MOV muxer options](https://ffmpeg.org/ffmpeg-formats.html#mov_002c-mp4_002c-ismv).
- The renderer outputs display-referred sRGB. The encoder keeps those code
  values and explicitly converts full-range RGB to limited-range Y′CbCr
  using BT.709 coefficients, with left-centred chroma and sRGB transfer tags.
  This avoids a resolution-dependent default matrix and a second transfer
  curve. See [ITU-T H.273](https://www.itu.int/rec/T-REC-H.273),
  [FFmpeg scale](https://ffmpeg.org/ffmpeg-filters.html#scale), and
  [libswscale flags](https://ffmpeg.org/doxygen/8.1/swscale_8h_source.html).
  Player colour management and chroma reconstruction still vary.
- MKV uses [FFV1 v3](https://www.rfc-editor.org/rfc/rfc9043.html) in BGRA
  with independently decodable frames and slice CRCs, plus unmodified
  stereo float32 PCM. Decoding back to packed RGBA restores all four bytes
  per pixel, including alpha. The PCM and pixels are the comparison source.
  Matroska packet presentation timestamps may be rounded to milliseconds.
- [FFmpeg codec options](https://ffmpeg.org/ffmpeg-codecs.html) expose x264 CRF.
  The optional [NVIDIA SDK guidance](https://docs.nvidia.com/video-technologies/video-codec-sdk/13.0/nvenc-video-encoder-api-prog-guide/)
  motivates testing variable bitrate target quality, lookahead and B-frame
  references for recorded footage. This workload already has a CPU readback.
  Using NVENC here still uploads the converted video and incurs GPU overhead.

## Streaming and failure handling

Two independently blocking video/audio pipes can stall during probing if the
consumer requests additional data from one while the producer blocks on the
other. A single local stream carries an interleaved pair of raw chunks with
16 bytes of framing per video frame, plus a one-time 324-byte header. The
[AVI RIFF layout](https://learn.microsoft.com/en-us/windows/win32/directshow/avi-riff-file-reference)
is used solely for transport. The local decoder supports the
[RGBA FourCC](https://ffmpeg.org/doxygen/6.1/riff_8c_source.html) and treats
zero RIFF and movi sizes [on a pipe](https://ffmpeg.org/doxygen/6.1/avidec_8c_source.html)
as running to EOF. This avoids seeking, raw-video temporary files, and a
separate remux. The transport is specific to FFmpeg on little-endian Linux.

The cursor advances only after the whole image and PCM block are accepted.
Scatter/gather sends point at the mapped GPU readback without an intermediate
CPU image copy. Socket and FFmpeg copies still occur. Slow encoding
back-pressures the offline producer. The application stores one reusable PCM
block and keeps no queue of host-side raster copies. At 1920×1080 and 60 Hz
the raw image traffic is 497.664 MB/s, plus 384 kB/s for stereo float PCM.
Two mapped readback buffers hold 15.82 MiB. The encoder has its own working
set, especially when using lookahead.

Output is a local file, passed to a child with explicit argv and no shell.
A same-directory temporary file is renamed on successful FFmpeg exit.
Exception paths close the socket, reap the child and discard the temporary
file. An existing output survives an abandoned render. SIGKILL or a host
crash can still leave an unfinished hidden temporary file. The child never
changes the parent's signal handlers or CPU affinity.

## Data credit

The GPU smoke test uses adapted [© Kartverket](https://www.kartverket.no/)
Norwegian terrain under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
See [asset sources](../../assets/SOURCES.md) for survey and transformation
details. The default container comment credits the Norwegian terrain. Set
`FilmOptions::credit` for the actual source attribution on other routes.

## Initial checks

FFmpeg 6.1.1 on Ubuntu 24.04, Vulkan validation enabled for the first capture.
A 640×360 fin camera over the fjord at 60 Hz produced 24 H.264 frames and
19,200 stereo sample pairs. The file took 71,023 bytes. The mean RGB
error corresponded to 39.30 dB PSNR. The channel correlations against the
synthesizer at zero delay were 0.99143 and 0.99140. The NVIDIA hardware
path at CQ 18 measured 41.51 dB at 225,926 bytes. For a separate 12-frame
MKV pass the 11,059,200 RGBA bytes and 76,800 PCM bytes matched exactly.
The short runs include startup and flush, and do not estimate sustained
game FPS. GPU timestamp p50/p95 for RGBA readback measured 0.076/0.085 ms at
640×360 and 0.338/0.498 ms at 1280×720. This motivated testing a compact
GPU conversion for MP4. Neither readback runs during play.

## GPU conversion for MP4

For high resolution capture add `$(BUILD)/shaders/film.comp.spv` as an
order-only prerequisite of the exporter and include `filmgpu.hpp`. The
optional helper needs a stable offscreen RGBA8 storage image, a width
divisible by four and an even height. Create the readback before the frame
queue so exception cleanup drains busy slots before freeing the mapping.

```cpp
fly::FilmNV12 packed;
packed.create(gpu, renderer.final);
fly::Film film(path, size.width, size.height, 60, 1, {.threads = 2, .nv12 = true});
// Immediately after renderer.record(...) and before submitting the same command buffer
packed.record(cmd, slot);
// After this slot's fence, fill film.pcm() with the matching observation, then
film.frame(packed.pixels(slot));
```

The display shader and the temporal history remain untouched. One compute
pass reads the final display in GENERAL layout, converts to video range and
packs [NV12](https://learn.microsoft.com/en-us/windows/win32/medfound/recommended-8-bit-yuv-formats-for-video-rendering)
directly into a coherent host-visible storage buffer. A 32-thread row
writes two 128-byte luma spans and one 128-byte interleaved CbCr span.
Step size between slots is rounded up to the device's storage-buffer offset
alignment. A shader-write to host-read dependency and the slot fence protect
the CPU read. See [Vulkan storage image synchronization](https://docs.vulkan.org/guide/latest/storage_image_and_texel_buffers.html),
[host coherency](https://docs.vulkan.org/spec/latest/chapters/synchronization.html)
and [NVIDIA's mapped memory guidance](https://docs.nvidia.com/cuda/cuda-c-best-practices-guide/index.html#zero-copy).
No separate transfer submission or CPU conversion is necessary. NVENC via
the FFmpeg process still needs an upload.

Colour sampling is a frequent source of apparent softness or displaced
colour edges. [H.274](https://www.itu.int/rec/T-REC-H.274)
and the [Academy Software Foundation's chroma siting tests](https://academysoftwarefoundation.github.io/EncodingGuidelines/ChromaSitingTests.html)
motivate explicit treatment of phase. Use the horizontal sample position
2i and vertical position 2j + ½, the left-centred grid signalled to the
decoder. Luma retains every input sample. Chroma uses a separable,
unit-sum low-pass filter with weights sinc(x/2) sinc(x/4), truncated at
four pixels, where sinc(x) = sin(πx)/(πx). Thus two horizontal taps vanish.
Vertical filtering happens in display R′G′B′ before projecting to CbCr,
which commutes with the linear colour matrix. This saves repeated matrix
operations. Halo samples clamp to the image boundary and the output is
limited to the nominal chroma range. Like other finite windowed-sinc
filters this can ring on hard saturated edges.

At 1920×1080/60 the display-to-CPU and socket payloads each fall from
497.664 to 186.624 MB/s, a 62.5% reduction. Two mapped slots together use
5.93 MiB. There are up to 56 image reads per 4×2 block, or 58.1 MB of
logical input reads per 1080p frame, with overlapping taps reusing cached
neighbours. This is an instruction-level count, not measured DRAM traffic.

RTX 4060 Laptop GPU on Vulkan 1.4 with sync validation, 80 alternating
pairs after eight warmups. Each pair copied a full RGBA image then converted
the same image to NV12 using the shader. Times include the corresponding
layout transitions and host barriers. The second stage may benefit from
warm caches. An engine-rendered check follows below.

| 1920×1080 stage | p50 ms | p95 ms | p99 ms | max ms |
| --- | ---: | ---: | ---: | ---: |
| RGBA image readback | 0.632 | 0.649 | 0.715 | 0.754 |
| GPU conversion and NV12 readback | 0.258 | 0.287 | 0.295 | 0.529 |

The scalar reference recomputes taps in double precision and applies the
matrix before a direct two-dimensional convolution. Saturated bars and
high-frequency noise match byte-for-byte at 32×18 and 132×34 on both
slots. At 640×360 four out of 345,600 bytes per slot differ by one code
value, consistent with floating-point rounding. No value differs more.
The same input and camera sequence rendered twice over 24 frames had
identical RGBA and audio bytes on this device. Cross-driver determinism
has not been established.

## Encoding trade-offs

To choose a compact hardware preset, I measured the same 24 uncompressed
1280×720 frames at 60 Hz with the same audio, VBR high-quality tuning,
P6, three B-frames, 16-frame lookahead and spatial and temporal adaptive
quantization. The software encoder was x264 veryfast CRF 17. This is a
short comparison on one view including the keyframe. PSNR here compares
decoded RGB with the original display RGB and says little about temporal
artifacts and subjective quality.

| Encoder | File bytes | RGB PSNR |
| --- | ---: | ---: |
| x264 CRF 17 | 214,429 | 40.37 dB |
| NVENC CQ 22 | 484,496 | 41.89 dB |
| NVENC CQ 26 | 281,887 | 41.01 dB |

CQ 26 retained a 0.64 dB margin over the software result on this sample,
with 42% fewer file bytes than CQ 22. It is the selected optional hardware
setting. The smaller software output remains the portable default. Quality
target modes allow bitrate to vary with scene content and motion.

## Reproduction

From the repository root with the workstation's reservation wrapper,
after preparing the normal renderer assets and shader toolchain. The
verification script uses Python 3, NumPy and local FFmpeg/ffprobe. It reads
the test fixtures to compute numerical differences without changing images.
The test-only dump flag saves a bounded RGBA and float PCM reference next
to each clip. The regular exporter writes neither sidecar.

```sh
mkdir -p .cache/film
run=$(mktemp -d .cache/film/check.XXXXXXXX)
.cache/reserved make -s -j2 -f Makefile -f research/film/lab.mk BUILD=build-film \
    build-film/filmtest build-film/filmcolor build-film/film
env FLY_JOB=cpu .cache/reserved build-film/filmtest "$run/suite"
env FLY_JOB=cpu .cache/reserved python3 research/film/verify.py "$run/suite/"*.mp4 "$run/suite/"*.mkv
.cache/reserved tools/validate build-film/filmcolor
.cache/reserved tools/validate build-film/film "$run/fin.mp4" 24 640 0 1 2 1
.cache/reserved build-film/film "$run/fin.mkv" 12 640 0 1 2 0
env FLY_JOB=cpu .cache/reserved python3 research/film/verify.py "$run/fin.mp4" "$run/fin.mkv"
# Optional when NVIDIA H.264 is available
.cache/reserved build-film/film "$run/nv.mp4" 24 640 1 1 1 1
env FLY_JOB=cpu .cache/reserved python3 research/film/verify.py "$run/nv.mp4"
```

The GPU test takes output, frame count, width, NVENC flag, raw dump flag,
video worker count and NV12 flag. It uses a fin camera, the real renderer
and the aircraft flight model stepped at 240 Hz. Its fixed 60 Hz output
runs four simulation steps per frame. The CPU tests cover frame cadence
at 240, 60, 60000/1001 and 30000/1001 Hz, odd dimensions in MKV, an MP4
shorter than one AAC access unit, non-finite or incomplete input,
abandonment, file names containing spaces and replacing a previous output.
The 37-frame fractional-rate MP4 carried exactly 29,630 stereo pairs in
its track duration, and the 29-frame fractional MKV preserved 46,446 pairs
byte-for-byte. The one-frame MP4 duration was 800 pairs. Full AAC decoding
yielded an additional 224 samples after that track's logical end.

## Integrated comparison and limits

A later build, following other renderer and synthesizer changes, produced
identical source RGBA and PCM bytes across the three runs below. Each used
24 offscreen frames at 640×360. Both x264 encodes measured 39.24 dB RGB
PSNR to two decimals. The per-channel zero-lag correlations against generated
PCM were 0.99120/0.99133 for all three files. Both tracks started at zero,
the duration corresponded to exactly 19,200 pairs and the decoded AAC
elementary stream had 256 extra tail samples beyond that duration.
The verification script also checks every video presentation timestamp and
audio packet continuity. Four-channel and float comparisons use the MKV path.

| Encoder and input | File bytes | RGB PSNR | GPU p50/p95 ms | Frame submission p50/p95 ms | Export seconds |
| --- | ---: | ---: | ---: | ---: | ---: |
| x264, RGBA | 75,639 | 39.24 dB | .077/.089 | 5.228/8.362 | .277 |
| x264, GPU NV12 | 75,692 | 39.24 dB | .050/.052 | 1.698/5.323 | .176 |
| NVENC CQ 26, GPU NV12 | 96,709 | 40.00 dB | .050/.052 | .083/.697 | .444 |

These short timings include startup and encoder flush, plus separate raw
reference dumps. The NVENC pass ran under validation. Submission time
includes socket stalls, excludes the last call before flush, and is sensitive
to scheduling. One startup stall exceeded 212 ms on NVENC. For a separate
36-frame 1920×1080 sample with dumps disabled, x264 took 0.893 s and NVENC
0.669 s from encoder creation through flush. Both measured 0.320 ms median
GPU conversion and readback. The encoder-specific p95 times for this GPU
stage were 0.360 and 0.717 ms. Peak process RSS reported by GNU time was
271,216 and 400,096 KiB respectively, excluding any accounting of GPU VRAM.
Those two runs spanned changes to other shaders. Treat the results as
indicative offline throughput on one busy workstation and one physical CPU
core, with the two SMT siblings available. They do not predict gameplay
performance or a sustained recording rate.

The local pipe also passed a demux-only test beyond the 32-bit file size
boundary. A test receiver ran ffprobe with `-f avi -count_packets` on stdin.
Sending 1,170 repetitions of a real 1280×720 RGBA frame and its 800-pair
audio block produced 4,320,595,044 bytes on the socket. FFprobe reported
1,170 video and 1,170 audio packets with no raw file written. Separate
fault-injection runs removed FFmpeg from the child search path or supplied
an immediately failing executable. Both surfaced a caught exception and
left the previous output intact with no temporary file or SIGPIPE exit.
The C++ fixture and film transport also passed a build with
`-fsanitize=address,undefined`, leak detection and undefined-behaviour
halt enabled. The prebuilt Sound object and external FFmpeg executable
were outside that instrumentation.
