# When does a smaller point pay for its write?

Use doubles for live positions. The [96-bit address](bound.md) is a candidate for
static collections that will be read many times.

The [reader experiment](scan.md) began with prepacked points. Here we start
with the same original double array on both sides. We either read it directly
or pay for [one conversion](write.hpp) and then read the result. Each scan
changes the reference and writes double offsets. Quantisation changes the
input positions by at most 73.337384 µm. The full-precision side retains the
original data.

| Scans of 2,097,152 scattered points | GCC throughput relative to doubles | Clang |
|---:|---:|---:|
| 1 | 0.38× | 0.40× |
| 4 | 0.85× | 0.88× |
| 8 | 1.07× | 1.02× |
| 16 | 1.23× | 1.28× |

Eight scans were close to a tie. Sixteen gave a clearer win. None of the
tested counts through 16 won for 4,096 scattered points. The writer alone
took 2.67 ns per point with GCC and 1.92 with Clang versus 33.21 and 37.69
for the scalar encoder on the large array. [Results](write_results.csv)
are median thread nanoseconds per point across 15 pairs on CPU 14. Speedup
is the median of paired ratios. Zero scans compares the two writers. The
large workload uses streaming output stores. This excludes converting an
existing interleaved array to the input layout, allocation and downstream use.

## Making the original choice with one comparison

The [closest-point literature](https://arxiv.org/abs/2607.10479) explores
reductions of squared error to residuals for other lattices. Here the two
horizontal parities give an especially simple identity. Given the distance E
to the even site on one axis, the distance to the odd site is H − E. H is
the separation of the two sites. Hence the odd cost minus the even cost is
H(H − 2E). Sum the X and Y terms and select odd only if negative. At a face
use the shorter gap from the last even site to the face. The last site
inside is even on both axes with the current dimensions. Z is independent.

Take the absolute input in 2⁻³⁴ m ticks. Add ½ rounding downward, then take
the floor, to match the magnitude of [llround](https://sourceware.org/newlib/libm.html)
even just below a tie and above 2⁵². For each axis let h be half the period
and T the rounded magnitude. Estimate the cell by flooring a fused
multiply-add with reciprocal 1/(2h) and bias −2⁻¹⁶. The exact quotient is
below 2³³, so each binary64 rounding error is below 2⁻²⁰. The estimate can
only be the true floor or one less near a seam. The exact remainder from
that estimate is nonnegative and below 2h + 60 ticks. Comparing it with
h and 2h recovers the nearest even and odd sites respectively. The sign
of a tick rounded to zero must select the negative odd candidate, just like
the original tie rule. The integer cost expressions fit in 53 bits.

GCC and Clang matched the scalar addresses on 6,502,432 cases, including all
individual coordinate remainders, the bisector, rounding ties, seams and box
faces. Address and undefined-behaviour sanitizer checks passed. The writers
require the same AVX-512 features as the reader. From this directory use

```sh
out=$(mktemp -d)
for c in g++ clang++; do
  for p in write_check write_bench; do
    "$c" -std=c++20 -O3 -march=native -ffp-contract=off "$p.cpp" -o "$out/$p"
    taskset -c 14 "$out/$p"
  done
done
```
