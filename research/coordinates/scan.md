# When does the 12-byte point beat three doubles?

**For a large scan, yes.** Reading 2,097,152 points distributed across the
test world and writing three double offsets per point ran at **1.56× the
throughput of doubles with GCC and 1.62× with Clang**. A small collection of
unrelated points still favoured doubles. Groups of nearby points could beat
doubles even in a small working set.

This experiment changes how we read [the original addresses](layers.hpp).
The 96 bits, grid, extent, equal-height property and [73.337384 µm upper
bound](bound.md) stay the same. No group origin or per-point metadata is
stored. The test buys speed by batching work and reading fewer bytes.
The original quantisation still discards information present in three doubles.

## What was slow?

In [the original loop](bench.cpp), doubles were ready to subtract. The packed
reader had to divide a block number by 4,600, split the resulting row by
5,305, extract three fields from the other 64 bits, stagger odd rows, recover
the coordinates and clamp them to the box. Only then could it subtract the
reference and narrow the result.

GCC 13.3 replaced the constant divisions with multiplies and shifts. The
first quotient still fed the second. Its steady-state loop took **72
instructions for one packed point**. The double loop used **28 instructions
for 16 points** on this Ryzen 7 7840HS. These are counts from the compiled
loop bodies, including loop control. Instructions can overlap and have
different costs. The ratio of instruction counts does not predict speedup.

[The new reader](scan.hpp) gives both inputs the same layout. Store up to 16
first words together, then 16 second words, then 16 third words. Repeat for
the next group. Short final groups take exactly their own size. We can
still retrieve one point by index. The three words of that point may now
span three cache lines. Transposing an existing buffer costs extra.

## Measurements

The operation is one offset per stored point from a common reference.
Both sources hold the **same reconstructed sites** so the outputs can be
checked bit for bit. The double reader simply subtracts. It pays no decoding
cost. Each output is a separate buffer in the same component order.

Median thread nanoseconds per point on logical CPU 14, one thread. Lower is
faster. Each time is the median of five run medians. Speedup is the median
of five within-run median ratios, each based on 31 paired measurements.
A value above 1 favours the packed reader.

| World points | Output per axis | GCC doubles | GCC packed | GCC speedup | Clang doubles | Clang packed | Clang speedup |
|---|---|---:|---:|---:|---:|---:|---:|
| 4,096 scattered | f64 | 0.347 | 0.540 | 0.64× | 0.349 | 0.546 | 0.64× |
| 4,096 grouped | f64 | 0.352 | 0.270 | 1.31× | 0.350 | 0.272 | 1.29× |
| 4,096 scattered | f32 | 0.265 | 0.659 | 0.40× | 0.268 | 0.685 | 0.39× |
| 4,096 grouped | f32 | 0.267 | 0.368 | 0.72× | 0.267 | 0.377 | 0.71× |
| 4,096 grouped, aligned reference | f32 | 0.267 | 0.174 | 1.52× | 0.270 | 0.178 | 1.54× |
| 2,097,152 scattered | f64 | 1.032 | 0.663 | 1.56× | 1.047 | 0.649 | 1.62× |
| 2,097,152 scattered | f32 | 0.814 | 0.715 | 1.12× | 0.842 | 0.729 | 1.15× |
| 2,097,152 grouped, aligned reference | f32 | 0.837 | 0.550 | 1.50× | 0.812 | 0.534 | 1.52× |

- **Scattered** means independent valid block numbers and payloads across the
  box. Memory access is sequential in every test. No random pointer chasing.
- **Grouped** uses 256 points in a 128 m cube inside each selected block.
  The reference is (100000.123456789, −200000.11111111, 12000.056789) m.
  **Aligned** repeats the same data with (100000, −200000, 12000) m, the
  reference in the original benchmark. There is no rounding of the reference
  to force the shortcut.
- Both readers use ordinary writes for the small test and streaming writes
  plus a store fence for the large test above. The latter is a write-once
  workload. If the result is consumed immediately, ordinary writes can be
  preferable. With ordinary writes the large scattered f64 speedups were
  1.53× and 1.48× respectively. The [full results](scan_results.csv) include
  both choices, wall time, CPU time, cycles, retired instructions and wins.
- With ordinary writes and scattered input, the first winning size sampled
  was 262,144 points for f64 and 524,288 for f32 on both compilers. These
  are brackets from a size sweep. The crossover will vary with cache use,
  concurrent work and the next calculation.

### Why fewer bytes matter

The large scan reads **24 MiB instead of 48 MiB** and writes 48 MiB for
f64 output. In the main series GCC retired 4.96 instructions per point for
packed input versus 1.56 for doubles, yet used 3.08 cycles versus 4.75.
The packed reader won 302 of 310 paired large scattered f64 scans across
both compilers. It won 2 of 310 with 4,096 scattered points.

To isolate input traffic, the padding control runs the same general decoder
twice. One source adds 32 unused bytes after every eight 32-bit words. Its
loads touch twice as many cache lines. Both use the same instructions per
point to the precision of the counters, and identical arithmetic and outputs.

| Control with f64 output | GCC padded | GCC dense | Clang padded | Clang dense |
|---|---:|---:|---:|---:|
| 4,096 points, ordinary writes | 0.587 | 0.580 | 0.568 | 0.564 |
| 2,097,152 points, streaming writes | 0.989 | 0.686 | 1.049 | 0.682 |

The hot data barely changed. On the large scan the compact layout alone
improved throughput by 1.47× and 1.49×. This control also changes stride
and prefetch behaviour. It does not measure DRAM traffic directly.

### Contention and limits

The main series ran after the other project's simulation workers were kept
off physical core 7. The OS could still schedule other work. Its sibling
CPU 15 was 4.5–8.0% busy across the ten runs. The second series added the
padding control and repeated the comparisons under variable load, with
7.7–81.6% sibling activity. Large scattered f64 still won 295 of 310 pairs.
In the run with the busiest sibling, scattered f32 with streaming writes
fell to 0.81×. Thread CPU time excludes time waiting for the scheduler.
Shared execution resources, clocks and memory pressure still affect it.

Encoding, sorting, layout conversion, selection of a visible set and
downstream work are outside timing. The numbers say nothing about GPU
throughput or game FPS. A point updated by tiny increments should keep its
higher-precision state. Quantising after every update can erase the motion.

## Why the answer is unchanged

The specification is `layers::restore(address) - reference`, optionally
followed by conversion to float. Inputs are valid addresses and a finite
binary64 reference in the box. All proofs assume round-to-nearest, ties to
even, gradual underflow and no reassociation.

### Two independent quotients

Let B be the unsigned block number. The old calculation of the Z block was
`floor(floor(B / 4600) / 5305)`. Both divisors are positive integers and B
is nonnegative, so this equals `floor(B / 24403000)`. The processor can
evaluate the row and Z quotients side by side, eight points at a time.

For a divisor d and integer centre C the reader computes

```text
floor(fma(B, 1/d, 0.5/d − C))
```

The exact quantity before flooring lies at least 0.5/d from a boundary.
Even for the larger divisor this is above 2.04 × 10⁻⁸. Here B/d is below
10⁶, |C| is below 5 × 10⁵, and the magnitude of the final result before
flooring is below 10⁶. With binary64 unit roundoff 2⁻⁵³, the reciprocal
error multiplied by B, the rounded constant (including the division by d)
and the fused operation contribute less than 4 × 10⁻¹⁰ in total. The
half-unit shift prevents errors on both sides of exact multiples.

In the code, C for the first quotient is 5305 × 88 + 2652. The second uses
88. Subtracting these integers early centres the coordinates. Since Y has
an odd number of blocks, half a Y block is still subtracted from the low
field. The full X half-step index includes the low bit of Y.

All the index arithmetic is integer-exact in binary64. Even the largest
unclipped tick count is below 2⁵³. The scales are integer multiples of
2⁻³⁴ m. Multiplying by the scale introduces no rounding. For double output,
[VRANGEPD with control 2](https://www.intel.cn/content/dam/develop/external/us/en/documents/319433-024-697869.pdf#page=1006)
clamps the magnitude and keeps the sign. Subtraction follows.

For float output, let F(t) convert `t − reference` to binary64 and then
binary32. F is monotone. Applying F to the raw coordinate and clamping
between F(−limit) and F(limit) gives the same answer as clamping first.
The product in the fused subtraction is exact. At the endpoints an exact
cancellation gives positive zero under the specified rounding mode.

### Reusing one origin

Compare all 16 block numbers with the previously decoded block, or with
the first one on a change. If any disagree, use the general reader. Outer
blocks also take that path. The reader retries sharing every 4,096 points.

For an interior block, let O be its corner and L a point's displacement
inside it. Both O and L, and the sum O + L, are exact in binary64.
Rewriting `(O + L) − ref` as `(O − ref) + L` can still introduce an error.
For example, take X index −1 on row 0 and reference X = 0.1 m. The two
orders give −0.10010366027709097 and −0.10010366027708528 m respectively.

- For the general shared-origin calculation, [TwoSum, algorithm 1](https://www.tuhh.de/ti3/paper/rump/OgRuOi04a.pdf#page=1)
  checks whether `O − ref` is exact on all axes. If so, one [fused multiply-add](https://docs.nvidia.com/cuda/floating-point/index.html)
  per axis incorporates L and rounds once. Otherwise the general reader
  handles the point.
- For float output, a stronger test allows 16 lanes of float arithmetic.
  All block origins are multiples of 2⁻¹³ m. If the reference also lies on
  that grid and each |O − ref| ≤ 2,048 m, the offset is at most 2²⁴ such
  steps and is exact in binary32. The local indices and scales are also
  exact in binary32. The exact sum is a multiple of 2⁻³⁴ m with magnitude
  below 2,500 m, hence fits in binary64. Fusing the multiply and add in
  binary32 therefore rounds exactly as the reference reader does on its
  final conversion. We never move the reference to make this test pass.

**Error budget.** The stored point retains the original 73.337384 µm bound.
Across the whole box, subtracting a binary64 reference adds at most
`hypot(2⁻³⁴, 2⁻³⁴, 2⁻³⁸)` m of rounding, under 0.000083 µm. For two
independently quantised endpoints allow two storage errors. Narrowing a
long offset to float can add centimetres. Bitwise agreement with the old
float result preserves that limitation too.

## Reproduce

From this directory on Linux with AVX-512 F, DQ, VL and VBMI2, run

```sh
lscpu -e=CPU,CORE
python3 repeat_scan.py 14 15 > /tmp/explora-scan.csv
```

Use a pair of available hardware threads from one physical core. The first
runs the experiment. The second is monitored. Add `--compilers g++` to use
just GCC or `--runs 1 --passes 3` for a smoke test. Builds use C++20, O3,
native instructions and disabled implicit FMA contraction. The intrinsics
explicitly request the fused operations. The portable [scalar reader](layers.hpp)
continues to work on other CPUs.

[scan_check.cpp](scan_check.cpp) tests both quotient results on **all
4,294,928,000 block IDs**. Separately it compares 15,851,379 point/reference
pairs bit for bit with the scalar result. It sweeps every value of each
payload field, covers faces and corners, a single outlier in each lane,
near-zero cancellation, cutoff neighbours and short final groups. This
is a field sweep plus targeted and random testing, far short of exhausting
all possible combinations. GCC 13.3 and Clang 18.1.3 passed. Clang address
and undefined-behaviour sanitizers also passed.

[scan_bench.cpp](scan_bench.cpp) primes each buffer after switching, shuffles
the within-pair order and executes at least 1,048,576 points per sample.
[Linux perf events](https://man7.org/linux/man-pages/man2/perf_event_open.2.html)
count user-mode cycles and retired instructions for the calling thread.
Unavailable or multiplexed counters are omitted from the medians. Wall and
thread clocks work independently of counter access.

The [CSV](scan_results.csv) contains the original five runs per compiler
(`main`) and a second five after adding the padding control (`control`).
The current runner repeats the latter, which includes all main comparisons.
It alternates compiler order, uses seeds 8746–8750 for measurement order and
logs whole-run CPU activity from /proc/stat. In the padding rows `base`
denotes the 24-byte padded input. Everywhere else it denotes three doubles.
A speedup is paired base CPU time divided by packed CPU time. The percentiles
describe variation across passes, not confidence intervals.

[The write-cost experiment](write.md) includes the initial conversion and measures repeated reads.
