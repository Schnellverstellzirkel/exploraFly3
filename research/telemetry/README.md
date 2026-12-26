# Frame pacing telemetry

`engine/telemetry.hpp` and `engine/telemetry.cpp` provide a single-threaded CPU consumer for real frame intervals and the optional completed `fly::Times` from `engine/frames.hpp`. The consumer issues zero Vulkan calls. The caller controls timestamp acquisition separately through the `timing` argument to `Host::open`.

## Sampling

Include `telemetry.hpp`, compile `engine/telemetry.cpp` into the gameplay executable and pass the same object by const reference or pointer to the HUD. A typical loop takes one sample after each successful acquire. Skipping unsuccessful attempts preserves the time spent waiting.

```cpp
using Clock = std::chrono::steady_clock;
fly::Telemetry perf{1000. / 240.};
std::optional<Clock::time_point> prior;
// In the frame loop, after host.acquire() returns a non-null frame
auto now = Clock::now();
double wall = prior ? std::chrono::duration<double, std::milli>(now - *prior).count() : 0.;
prior = now;
perf.push(wall, traceGpu ? &frame->report : nullptr);
// frame->begin() clears the report count
```

Use the unscaled acquisition interval before simulation clamping. After an intentional break or a scene change, clear `prior` and call `perf.reset()` to begin fresh. A completed GPU report belongs to the previous use of that frame slot. Omit reports from old submissions when crossing a measurement boundary. Never correlate the current interval directly to a stage from a previous submission.

The live game passes elapsed wall time. The headless recorder instead uses the completed GPU duration as its primary series. In the recorder the rate therefore expresses GPU throughput including capture, independent of the requested film playback rate. For a run longer than 2,048 observations, `stats()` only summarizes the last window even though GPU stage totals span the run.

The [PresentMon metric definitions](https://github.com/GameTechDev/PresentMon/blob/main/README-ConsoleApplication.md) distinguish CPU frame cadence, GPU execution and display residency. This instrument measures application throughput. A compositor may discard or hold frames. The optional [Vulkan timestamp queries](https://docs.vulkan.org/samples/latest/samples/api/timestamp_queries/README.html) in `Frame` bracket GPU work from the first top-of-pipe to successive bottom-of-pipe markers. Their differences can include dependencies, overlap and waiting. They do not measure display latency or uniquely attribute a stall to a shader.

## What each readout means

* `fps()` divides the last 60 accepted frame intervals by elapsed seconds, using fewer during startup. This avoids bias from averaging reciprocal durations.
* `history()` is a read-only span of the last 120 intervals in chronological order, valid until the next mutation. Mirroring the first 119 positions of the 2,048-sample ring makes the span contiguous across wraps. Only those 119 writes per revolution get a second store.
* `stats()` covers up to the latest 2,048 wall samples. `p50` averages the two central observations for even counts. The upper percentiles use the empirical inverse CDF, [Hyndman–Fan type 1](https://stat.ethz.ch/R-manual/R-devel/library/stats/html/quantile.html), with one-based rank `ceil(p*n)`. For p99 and p99.9 this is exactly `n - floor(n/100)` and `n - floor(n/1000)`. For fewer than 100 and 1,000 observations respectively the maximum also supplies the tail. With a full window p99.9 is the third-slowest frame. The exact empirical rank still carries substantial sampling noise. The older offline `tests/cost.cpp` uses a different percentile convention.
* `overBudget` counts durations strictly above the configured target before converting samples to float milliseconds. One bit per frame retains this decision even when a period rounds up. `spikes` counts frames above twice the current median. Sustained slow cadence can have many budget misses and few spikes. This threshold is a diagnostic convention.
* `gpu()` and `stages()` accumulate independently since reset. Histogram upper edges in frame-budget units are inclusive at 1/32, 1/16, 1/8, 1/4, 1/2, 1 and 2. A last bin holds all larger values. A stage only contributes when marked. Repeated labels contribute per occurrence. Each mark position caches its last two name indices, then checks the label by content because shadow refresh, aircraft visibility, resolve mode and transfer path can change the mark sequence.
* Negative, zero and nonfinite wall durations are ignored. GPU intervals may be zero. A disabled or empty report leaves GPU statistics untouched. Up to 32 distinct labels of at most 23 bytes each are copied locally. `droppedMarks()` makes invalid marks and capacity overflow visible. Empty statistics read as zero.

## Choice of order statistic

[Raykov, ICDT 2023](https://drops.dagstuhl.de/entities/document/10.4230/LIPIcs.ICDT.2023.5) gives a logarithmic comparison bound and algorithm for maintaining one requested rank in a sliding window. Here one fixed small window supplies a median, two tails, a maximum and a moving spike threshold. A contiguous 8 KiB sorted index lets those queries share work. The ranks are exact for the stored binary32 observations. The practical cost is a linear shift in the worst case, at most 2,047 floats or 8,188 bytes per replacement. This tradeoff is specific to the fixed window.

[Khuong and Morin](https://arxiv.org/abs/1509.05053) measured the benefits of conventional sorted layouts for small arrays. [Skarupke](https://probablydance.com/2023/04/27/beautiful-branchless-binary-search/) discusses fixed-step binary search and [Lemire](https://lemire.me/blog/2019/01/16/faster-intersections-between-sorted-arrays-with-shotgun/) describes interleaving independent search chains. Once full, the index searches simultaneously for an outgoing and incoming lower bound in the same array. The expired value must already be present. The incoming value can also land past the end. Removing a position below the insertion rank shifts the latter down one. One overlapping move then repairs only the interval between those ranks. Equal replacements need no index work.

The implementation compares the three quartile boundaries at each step. Counting which are smaller picks a quarter with one level of dependent reads. Five iterations reduce 2,048 positions to a pair. Unsigned comparisons on the bits of positive finite IEEE binary32 values preserve their order. In a separate search-and-shift microbenchmark with 96 batches of 256 replacements, two ordinary lower bounds took 127 ns median, interleaved two-way float searches 75.6 ns and interleaved four-way unsigned searches 53.3 ns. These exploratory numbers exclude all other telemetry work.

The two rolling sums retain the low-order remainder from [TwoSum, described by Ogita, Rump and Oishi](https://ogilab.w.waseda.jp/ogita/math/doc/2005_OgRuOi.pdf). This handles cancellation when an exceptionally large delay leaves the window. An adversarial test inserts a duration of 2⁸⁰ ms and checks recovery to 500 fps and a 2 ms mean after expiry. This test exceeds the range of a physical frame clock. Floating-point reassociation would invalidate the compensation.

[HdrHistogram](https://hdrhistogram.github.io/HdrHistogram/), [DDSketch](https://www.vldb.org/pvldb/vol12/p2195-masson.pdf) and [OpenTelemetry exponential histograms](https://opentelemetry.io/docs/specs/otel/metrics/data-model/) are effective for broad streams and relative-error summaries. A fixed frame window allows inexpensive exact ranks and direct eviction. For the separate question of GPU budget occupancy, explicit histogram boundaries preserve exact counts at the target, including long stalls.

## Reproduction

```sh
.cache/reserved make -s -j2 -f Makefile -f research/telemetry/lab.mk BUILD=build-telemetry \
    build-telemetry/telemetry build-telemetry/telemetry-cost build-telemetry/telemetry-traffic
env FLY_JOB=cpu .cache/reserved build-telemetry/telemetry
env FLY_JOB=cpu .cache/reserved build-telemetry/telemetry-traffic
.cache/reserved taskset -c 14 build-telemetry/telemetry-cost
nm -uC build-telemetry/engine/telemetry.o
```

The regression compares independent full sorts and direct sums against the live object over 16,384 intervals, including repeated values, monotone reversals, alternating spikes, graph wraps, percentile boundary counts and a fixed-seed irregular stream. It also checks floating-point target ties, stage insertion and relabeling, missing marks, reset, invalid data and overflow.

Both the project GCC build and Clang 18.1 with AddressSanitizer and UndefinedBehaviorSanitizer passed. The sanitizer run used the same tests.

```sh
mkdir -p .cache/telemetry
.cache/reserved clang++ -std=c++20 -Iengine -isystem .deps/usr/include \
    -isystem .deps/usr/include/x86_64-linux-gnu -O1 -fno-omit-frame-pointer \
    -fsanitize=address,undefined -fno-sanitize-recover=all engine/telemetry.cpp \
    tests/telemetry.cpp -o .cache/telemetry/sanitizer
env FLY_JOB=cpu .cache/reserved .cache/telemetry/sanitizer
```

The object occupies 20,952 bytes on x86-64, including optional stage storage. Its only undefined symbols in the release build were `memmove`, `memset`, `strcmp` and `strlen`. The separate `telemetry-traffic` binary wraps libc `memmove` at link time. Over 8,256 post-warmup pushes it measured 8,256 moves averaging 2,751.4 bytes with a maximum of 8,056 bytes. This counts requested copy lengths, independent of cache hits. At 500 updates per second the implied read-plus-write volume is about 2.75 MB/s. The benchmark binary has no wrapper.

## Ryzen 7 7840HS measurements

Ubuntu 24.04, GCC 13.3, project C++20 `-O3` flags, pinned logical CPU 14. Three passes at full window size, 129 batches of 64 updates per pass. The table gives the median of each run's reported percentile in nanoseconds per frame. Data are synthetic, generated from a fixed-seed lognormal stream with 2 ms ties and 22 ms stalls. Traced cases feed 10 named GPU marks or 12 when a shadow and cloud refresh precedes the usual list. This isolates CPU aggregation from timestamp collection and HUD drawing.

| Work | Wall p50 | Wall p99 | Thread CPU p50 | Thread CPU p99 |
|---|---:|---:|---:|---:|
| Empty timed interval | 0.9 | 1.3 | 10.5 | 15.3 |
| Push | 61.7 | 89.5 | 71.2 | 114.7 |
| Push, graph span and FPS | 61.8 | 145.4 | 71.4 | 86.0 |
| Push and all rolling statistics | 74.4 | 121.5 | 83.9 | 112.1 |
| Push and stable stage histograms | 126.3 | 192.9 | 135.7 | 206.0 |
| All reads and extra stages every eleventh frame | 163.3 | 255.8 | 173.0 | 267.4 |
| All reads and alternating stage layouts | 194.0 | 338.1 | 203.7 | 348.3 |
| Copy and full sort, 4 per batch | 60,346.2 | 83,279.5 | 60,192.2 | 77,558.5 |
| Push and rolling statistics, 4 per batch | 97.8 | 162.8 | 250.5 | 348.2 |

At four updates per batch the live update and read took about 1/617 of the median wall time of copying and sorting. The full-sort baseline computes only the median, p99, p99.9 and maximum. Both checksums match. Thread CPU samples also include timing calls around the batch, most evident in batches of four. No timer cost was subtracted.

The alternate name index costs 32 bytes. A single-index build measured 367.2 ns median for alternating layouts and 121.0 ns for stable stages. Caching two reduced alternating-layout overhead to 194.0 ns with stable stages at 126.3 ns. Frequency and scheduling varied between runs.

Single-frame timing after writing one word per cache line of 256 KiB outside the timed interval gave 111 ns median and 211 ns p99 for a push. All operations with changing stages took 260 ns median and 591 ns p99. The empty timer measured 20 ns median. The largest observed displaced sample reached 10.96 µs during concurrent workstation activity. These are local observations without a real-time guarantee. Even at 500 frames per second, the measured 163.3 ns warm median corresponds to about 0.0082% of one 2 ms frame interval. It does not predict an improvement in game FPS.
