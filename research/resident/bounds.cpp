#include "patches.hpp"
#include "resident_bounds.hpp"
#include "resident_pages.hpp"
#include "stamp.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#ifdef __SSE2__
#include <immintrin.h>
#endif

using namespace fly;

namespace {
constexpr int offset(int level) {
    return (((leaves * leaves) >> (2 * level)) - 1) / 3;
}

void plain(Range *dst, const uint16_t *const p[5], int end) {
    for (int i = 0; i < leaves - 1; ++i) {
        Range range;
        for (int j = 0; j < 5; ++j) {
            for (int x = 0; x < 5; ++x) {
                range.add(p[j][i * 4 + x]);
            }
        }
        dst[i] = range;
    }
    Range tail;
    for (int j = 0; j < 5; ++j) {
        for (int x = gridSide - 4; x <= end; ++x) {
            tail.add(p[j][x]);
        }
    }
    dst[leaves - 1] = tail;
}

using resident::bounds::columns;
#if defined(__SSE2__) && (defined(__GNUC__) || defined(__clang__))
using resident::bounds::wide;
#define WIDE __attribute__((target("avx512bw")))

WIDE void wideParent(Range *dst, const Range *prev, int side) {
    auto flip = _mm512_set1_epi32(int(0xffff0000u));
    for (int j = 0; j < side; ++j) {
        for (int i = 0; i < side; i += 8) {
            auto a = _mm512_xor_si512(flip, _mm512_loadu_si512(prev + i * 2));
            auto b = _mm512_xor_si512(flip, _mm512_loadu_si512(prev + side * 2 + i * 2));
            auto c = _mm512_min_epu16(a, b);
            auto d = _mm512_min_epu16(c, _mm512_maskz_srli_epi64(255, c, 32));
            auto out = _mm512_maskz_cvtepi64_epi32(255, _mm512_xor_si512(flip, d));
            _mm256_storeu_si256(reinterpret_cast<__m256i *>(dst + i), out);
        }
        prev += 4 * side;
        dst += side;
    }
}
#endif

void legacy(PatchTree &tree, const Terrain &field, int x, int y) {
    tree.x = x;
    tree.y = y;
    auto &nodes = tree.nodes;
    nodes.resize(offset(0) + leaves * leaves);
    // Each bounds query includes the duplicated north/east sample on its
    // neighbour. A linear interpolation stays within these extrema.
    for (int j = 0; j < leaves; j++) {
        for (int i = 0; i < leaves; i++) {
            int u = x + i * patchSide, v = y + j * patchSide;
            Range bounds;
            for (int b = 0; b <= patchSide; b++) {
                auto row = field.values.data() + std::min(v + b, field.height - 1) * field.width;
                for (int a = 0; a <= patchSide; a++) {
                    bounds.add(row[std::min(u + a, field.width - 1)]);
                }
            }
            nodes[offset(0) + j * leaves + i] = bounds;
        }
    }
    for (int l = 1; l <= rootLevel; l++) {
        int n = leaves >> l;
        for (int j = 0; j < n; j++) {
            for (int i = 0; i < n; i++) {
                Range bounds;
                for (int k = 0; k < 4; k++) {
                    bounds.add(tree.at(l - 1, 2 * i + (k & 1), 2 * j + (k >> 1)));
                }
                nodes[offset(l) + j * n + i] = bounds;
            }
        }
    }
}

void legacy(Tiles &tiles, const Terrain &field) {
    int cols = field.width / gridSide;
    tiles.trees.resize(cols * (field.height / gridSide));
    for (size_t i = 0; i < tiles.trees.size(); ++i) {
        legacy(tiles.trees[i], field, (i % cols) * gridSide, (i / cols) * gridSide);
    }
}

void build(PatchTree &tree, const Terrain &field, int x, int y, int mode) {
    tree.x = x;
    tree.y = y;
    auto &nodes = tree.nodes;
    if (mode >= 5) {
        nodes = resident::zeroGrid<Range>(offset(0) + leaves * leaves);
    } else {
        nodes.resize(offset(0) + leaves * leaves);
    }
    for (int j = 0; j < leaves; ++j) {
        const uint16_t *rows[5];
        for (int k = 0; k < 5; ++k) {
            rows[k] =
                field.values.data() + x + std::min(field.height - 1, y + j * 4 + k) * field.width;
        }
        auto dst = nodes.data() + offset(0) + j * leaves;
        int end = std::min(field.width - 1 - x, gridSide);
        switch (mode) {
        case 1:
            plain(dst, rows, end);
            break;
        case 2:
        case 7:
            columns(dst, rows, end);
            break;
#if defined(__SSE2__) && (defined(__GNUC__) || defined(__clang__))
        default:
            wide(dst, rows, end);
            break;
#else
        default:
            throw std::invalid_argument("No wide implementation");
#endif
        }
    }
    for (int l = 1; l <= rootLevel; ++l) {
        int n = leaves >> l;
        auto src = nodes.data() + offset(l - 1);
        auto dst = nodes.data() + offset(l);
#if defined(__SSE2__) && (defined(__GNUC__) || defined(__clang__))
        if ((mode == 4 || mode == 5) && n >= 8) {
            wideParent(dst, src, n);
            continue;
        }
#endif
        for (int j = 0; j < n; ++j) {
            for (int i = 0; i < n; ++i) {
                auto p = src + j * n * 4 + i * 2;
                Range a = p[0];
                a.add(p[1]);
                a.add(p[n * 2]);
                a.add(p[n * 2 + 1]);
                dst[j * n + i] = a;
            }
        }
    }
}

void check(const Tiles &candidate, const Tiles &expected) {
    if (candidate.trees.size() != expected.trees.size()) {
        throw std::runtime_error("Tile count mismatch");
    }
    size_t count = 0;
    for (size_t t = 0; t < expected.trees.size(); ++t) {
        auto &a = candidate.trees[t], &b = expected.trees[t];
        if (a.x != b.x || a.y != b.y || a.nodes.size() != b.nodes.size()) {
            throw std::runtime_error("Tile layout mismatch");
        }
        count += a.nodes.size();
        for (size_t i = 0; i < a.nodes.size(); ++i) {
            if (a.nodes[i].lo != b.nodes[i].lo || a.nodes[i].hi != b.nodes[i].hi) {
                std::fprintf(stderr, "tile %zu node %zu [%u,%u] expected [%u,%u]\n", t, i,
                             a.nodes[i].lo, a.nodes[i].hi, b.nodes[i].lo, b.nodes[i].hi);
                throw std::runtime_error("Range mismatch");
            }
        }
    }
    std::fprintf(stderr, "%zu nodes exact\n", count);
}

void synthetic() {
    Terrain field;
    Tiles actual, expected;
    actual.trees.resize(1);
    expected.trees.resize(1);
    auto verify = [&](int x) {
        actual.trees[0].build(field, x, 0);
        legacy(expected.trees[0], field, x, 0);
        check(actual, expected);
    };
    field.width = 2 * gridSide;
    field.height = gridSide + 1;
    field.values.assign(size_t(field.width) * field.height, 32768);
    // Sample all values, including the unsigned extremes, on both sides
    // of the internal seam and on the north/east limits of the atlas.
    for (int j = 0; j < field.height; ++j) {
        for (int i = 0; i < field.width; ++i) {
            auto &v = field.values[j * field.width + i];
            v = uint16_t(40503u * i + 531u * j + (j ^ (i * 3u)));
            if (i == gridSide || i + 1 == field.width || j + 1 == field.height) {
                v = (i ^ j) & 1 ? 0u : 65535u;
            }
        }
    }
    verify(0);
    verify(gridSide);
    field.width = 57;
    field.height = 41;
    field.values.resize(field.width * field.height);
    verify(0);
}
} // namespace

int main(int argc, char **argv) try {
    if (argc == 1) {
        synthetic();
        return 0;
    }
    if (argc < 5) {
        std::fprintf(stderr, "usage: resident-bounds MODE REPEATS COLUMNS FILE...\n");
        return 2;
    }
    int mode = std::atoi(argv[1]), repeats = std::atoi(argv[2]), cols = std::atoi(argv[3]);
#if defined(__SSE2__) && (defined(__GNUC__) || defined(__clang__))
    if (mode >= 3 && mode <= 6 && !__builtin_cpu_supports("avx512bw")) {
        return 77;
    }
#endif
    Terrain t;
    t.load({argv + 4, size_t(argc - 4)}, cols);
    for (int i = 0; i < std::max(1, repeats); ++i) {
        Tiles candidate;
        resident_lab::Mark clock;
        if (!mode) {
            legacy(candidate, t);
        } else if (mode == 8) {
            candidate.build(t);
        } else {
            candidate.trees.resize(argc - 4);
            for (int k = 0; k < argc - 4; ++k) {
                build(candidate.trees[k], t, k % cols * gridSide, k / cols * gridSide, mode);
            }
        }
        clock.elapsed("bounds");
        if (!repeats) {
            Tiles expected;
            legacy(expected, t);
            check(candidate, expected);
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 3;
}
