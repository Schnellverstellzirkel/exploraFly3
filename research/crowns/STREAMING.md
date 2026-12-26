# Forest streaming experiment

These files are an optional post-0.2.0 integration. They use the existing
`fly::fillCrownPage` API and the same two-word `PackedCrown` layout. There
is no change to the running renderer. The placement data, sampling method,
licences, and terrain and clearance tests are in [README.md](README.md).

## Integration

Copy [crowns-stream.hpp](crowns-stream.hpp) and
[crowns-cache.hpp](crowns-cache.hpp) alongside the engine's `crowns.hpp`.
Both are header-only C++20. Use `-pthread` when needed by the host.
`fly::crown_stream::Source` borrows the terrain, CPU survey, validated
lane words and measured crowns. Keep these alive and immutable until
`Prefetch<>` is destroyed. In particular keep the CPU survey after
upload. Construct the queue during setup to prewarm the dictionary.

1. Own one `Prefetch<>` and one `Cache<framesInFlight>`. Build a list
   of newly requested pages, omitting resident or pending keys and
   prioritizing near pages. A key combines a SW-origin page index and
   either `Region::olden` or `Region::fjord`. Each island has 320² pages.
   A 4 km projection with 512 m of lookahead leaves 2.56 seconds at
   200 m/s. The benchmark includes every camera and page position
   within that distance plus 10 m of overhang.
2. Submit `queue.enqueue(requests)` once per batch. It returns the accepted
   prefix length. Retain the remainder for the next update. Poll
   `queue.front()` without waiting while in flight. `front(true)` blocks
   and is reserved for startup and verification. Use `cancel()` on a
   teleport, invalidate pending keys and reprioritize. Results from
   earlier epochs are skipped. The background thread sleeps when idle
   or full. Exceptions are reported to the rendering thread at `front`.
3. Check both CPU staging and device space before accepting a result.
   `cache.insert(result.key, result.range.count)` returns false for a
   duplicate, invalid size, or insufficient space. Keep the queue entry
   for a retry if out of space. An empty page is valid. Store bounds from
   `result.range` in the renderer's visibility grid. For each
   `cache.visit(key, callback)` the callback receives a contiguous
   `Run{first,source,count}` in units of records. Copy from
   `result.packed[source]` into device records starting at `first`.
   Call `queue.release()` only after copying or discarding that result.
   Visit the same runs when issuing 32-tree draw groups. CPU close-mesh
   selection can keep a small cache of near pages regenerated from the
   same inputs, avoiding host reads from write-combined memory.
4. Call `cache.retire(slot,key)` on departure. Use a slot whose fence
   covers all outstanding accesses to that allocation, including any
   previous transfer. Reclaim it with `cache.reclaim(slot)` only after
   the corresponding frame wait. Never overwrite an in-flight allocation.
   On teleport or with a full cache, defer ingestion until slots become
   free. Fences and Vulkan command recording remain on the foreground thread.

A 56 MiB storage buffer has 57,344 chunks of 128 records. Four-byte
page entries, two-byte chunk links and the occupancy bitmap use 941,056
bytes in total. With 32-tree draw groups and 65,536 extra near groups,
two sets of eight-byte group descriptors need at most 4.5 MiB. Two 1 MiB
staging slots would bring this to 62.5 MiB before any alignment padding.
The host result ring and request array are separate. A 1 MiB budget
per frame is a throttle. The paired-shift benchmark reached 989.6 KiB,
without guaranteeing an upper bound on arrivals or teleports.

## Measurements

[stream.cpp](stream.cpp) simulates device storage on the CPU and keeps
each retired chain for two further 128 m shifts. Two 4,512 m disks plus
overhang are moved north simultaneously 159 times. The independent
reference regenerates 31,608 delivered pages and compares the bounds,
counts and every byte in each run, then rechecks all final pages. The
test also passed 128 cancellation cycles with only two result slots,
shutdown under backpressure and recovery from an exception.

In the initial two-thread timing run, Ryzen 7 7840HS CPUs 14 and 15,
8,394 cold pages carrying 2,821,050 stems took 100.8–105.5 ms. Each
paired shift introduced 146 pages. Median latency to the last completion
was 2.08 ms and p99 was 3.47–3.51 ms. The foreground submission plus
CPU copying cost 0.069–0.072 ms median and 0.142–0.149 ms p99. The
benchmark waits between individual arrivals to measure total latency,
which includes the two SMT siblings competing. Foreground cost excludes
these waits, visibility traversal, rendering, and any GPU work.
Next-fit ordered allocation reduced median copy runs from 330 to 97
and maximum from 698 to 144 against a stack-based free list. The pool
peaked at 40.652 MiB including the delayed retirements. The subsequent
header extraction preserved every count and validated every byte. The
aligned 128-slot queue occupies 4,399,104 host bytes.

The design follows the [single-writer/single-reader ring](https://www.boost.org/doc/libs/latest/doc/html/doxygen/classboost_1_1lockfree_1_1spsc__queue.html)
with [release/acquire publication](https://eel.is/c++draft/atomics.order)
and [atomic waiting](https://eel.is/c++draft/atomics.wait). It uses the
standard library and does not depend on Boost. The sequence counter
changes before notifying a worker, avoiding dependence on transient flags.

## GPU tests

[transfer.cpp](transfer.cpp) uses the engine's Vulkan objects and frames
without a window. The probe reads 128 records per workgroup, spanning
32 MiB at a stride of 257 chunks, and verifies all output words on CPU.
It also tests transfer-copy regions, a compute scatter, and writes to
coherent device-local mappings when supported. Each changed chunk is
read back. These are storage tests, not timings of the forest draw.
For the staging path, copy the populated ranges with one batched
`vkCmdCopyBuffer`, followed by a synchronization2 dependency from
copy transfer writes to vertex shader storage reads before drawing.
Keep the staging slice until the matching frame fence. For coherent
mapped storage finish the host writes before submitting the frame.
See [Vulkan synchronization examples](https://docs.vulkan.org/guide/latest/synchronization_examples.html),
[streaming](https://docs.vulkan.org/tutorial/latest/Building_a_Simple_Engine/Advanced_Topics/Synchronization_and_Streaming.html),
[memory](https://docs.vulkan.org/spec/latest/chapters/memory.html)
and [NVIDIA's Vulkan recommendations](https://developer.nvidia.com/blog/vulkan-dos-donts/).

```bash
make -s -j2 -f Makefile -f research/crowns/lab.mk BUILD=build-crowns \
    build-crowns/{crown-stream,crown-transfer,crown-budget}
build-crowns/crown-budget
build-crowns/crown-stream
build-crowns/crown-stream bench
build-crowns/crown-stream bench stack
tools/validate build-crowns/crown-transfer
build-crowns/crown-transfer bench
```

Both RTX 4060 Laptop and RADV Phoenix passed synchronization validation
and readback. The benchmarks rotate method order, discarding eight warmups
before 64 trials. GPU timestamps include only the command work. CPU times
for uploads include copying from a CPU array and a host fence. Region and
index construction happens before timing. The test waits for every
submission and does not model concurrent draws or presentation.

| GPU and method | Read 4 MiB median / p95 ms | Read 16 MiB median / p95 ms |
|---|---:|---:|
| RTX host cached | .316 / .404 | 1.255 / 2.751 |
| RTX device local | .019 / .025 | .069 / .090 |
| RTX mapped device local | .019 / .025 | .070 / .091 |
| RADV host cached | .070 / .084 | .276 / .333 |
| RADV device local | .064 / .077 | .258 / .308 |
| RADV mapped device local | .064 / .077 | .259 / .302 |

For 512 KiB updates split across 128 disjoint ranges on RTX, staging plus
one copy command took .021 ms of CPU fill, .013 ms of CPU recording and
.042 ms of GPU execution at the median. Compute scatter took .022, .003
and .045 ms respectively. Direct writes to coherent device-local memory
took .047 ms CPU median, .050 ms p95, without a GPU copy command. At
1 MiB the direct path took .093 ms median and .104 ms p95. For this
small, intermittent upload, use a persistent coherent device-local
mapping when available and use transfer staging as the portable fallback.
The engine's default host allocation on RTX selects heap 1, type 3. It
does not satisfy the device-local condition. The tested mapping used
heap 0, type 4, with all three local, host-visible and coherent flags.
