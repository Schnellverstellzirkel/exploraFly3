#include "terrain.hpp"
#include <immintrin.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <bit>
using namespace fly;
using Clock = std::chrono::steady_clock;
using Scan = uint64_t (*)(const uint16_t *, int, int);

__attribute__((noinline)) uint64_t sse2(const uint16_t *v, int w, int h) {
    uint64_t sum = 0;
    for (int y = 2; y < h - 2; y++) {
        auto p = v + y * w;
        for (int x = 0; x < w; x += 8) {
            auto load = [&](int i) {
                return _mm_loadu_si128(reinterpret_cast<const __m128i *>(p + x + i));
            };
            auto c = load(0);
            auto eq = [&](int i) { return _mm_cmpeq_epi16(c, load(i)); };
            auto pair = [&](int d) { return _mm_and_si128(eq(-d), eq(d)); };
            auto sea =
                _mm_cmpeq_epi16(_mm_subs_epu16(c, _mm_set1_epi16(2048)), _mm_setzero_si128());
            auto flat = _mm_and_si128(_mm_and_si128(pair(1), pair(w)), pair(2 * w));
            unsigned mask = _mm_movemask_epi8(_mm_andnot_si128(sea, flat)) & 0x5555;
            while (mask) {
                sum += x + std::countr_zero(mask) / 2 + y * w;
                mask &= mask - 1;
            }
        }
    }
    return sum;
}

template <int mode>
__attribute__((target("avx512bw"), noinline)) uint64_t wide(const uint16_t *v, int w, int h) {
    uint64_t sum = 0;
    for (int y = 2; y < h - 2; y++) {
        auto p = v + y * w;
        for (int x = 0; x < w; x += 32) {
            auto c = _mm512_loadu_si512(p + x);
            unsigned mask = _mm512_cmpgt_epu16_mask(c, _mm512_set1_epi16(2048));
            if (mode == 3 && !mask) {
                continue;
            }
            mask &= _mm512_cmpeq_epu16_mask(c, _mm512_loadu_si512(p + x - 1));
            mask &= _mm512_cmpeq_epu16_mask(c, _mm512_loadu_si512(p + x + 1));
            if ((mode == 1 || mode == 3) && !mask) {
                continue;
            }
            mask &= _mm512_cmpeq_epu16_mask(c, _mm512_loadu_si512(p + x - w));
            mask &= _mm512_cmpeq_epu16_mask(c, _mm512_loadu_si512(p + x + w));
            if (mode == 2 && !mask) {
                continue;
            }
            mask &= _mm512_cmpeq_epu16_mask(c, _mm512_loadu_si512(p + x - 2 * w));
            mask &= _mm512_cmpeq_epu16_mask(c, _mm512_loadu_si512(p + x + 2 * w));
            while (mask) {
                sum += x + std::countr_zero(mask) + y * w;
                mask &= mask - 1;
            }
        }
    }
    return sum;
}

int main(int argc, char **argv) {
    if (argc < 3 || !__builtin_cpu_supports("avx512bw")) {
        return 2;
    }
    Terrain t;
    t.load({argv + 2, size_t(argc - 2)}, std::atoi(argv[1]));
    Scan variants[]{sse2, wide<0>, wide<1>, wide<2>, wide<3>};
    uint64_t sum = 0;
    for (int k = 0; k < 8; ++k) {
        for (int j = 0; j < 5; j++) {
            int f = (j + 3 * k) % 5;
            auto now = Clock::now();
            auto cpu = std::clock();
            uint64_t check = variants[f](t.values.data(), t.width, t.height);
            auto used = std::clock() - cpu;
            double ms = std::chrono::duration<double, std::milli>(Clock::now() - now).count();
            std::printf("%d,%.3f,%.3f\n", f, ms, used * 1000. / CLOCKS_PER_SEC);
            if (sum && sum != check) {
                return 1;
            }
            sum = check;
        }
    }
}
