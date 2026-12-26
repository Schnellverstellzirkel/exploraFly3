#include "crowns.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>
#include <random>
#include <stdexcept>
#include <zstd.h>

namespace {
using namespace fly;
using Clock = std::chrono::steady_clock;

void save(const char *path, const void *bytes, size_t size) {
    auto f = fopen(path, "wbx");
    if (!f || fwrite(bytes, 1, size, f) != size || fclose(f)) {
        throw std::runtime_error("Can't stage data");
    }
}

void read(const char *path, void *bytes, size_t size) {
    auto f = fopen(path, "rb");
    if (!f || fread(bytes, 1, size, f) != size || fclose(f)) {
        throw std::runtime_error("Can't read benchmark data");
    }
}

struct Timing {
    std::vector<double> cpu, wall;

    void print(const char *label, size_t bytes) {
        printf("%14s %7zu B", label, bytes);
        for (auto *t : {&cpu, &wall}) {
            std::sort(t->begin(), t->end());
            auto q = [&](size_t k) { return (*t)[(t->size() - 1) * k / 100]; };
            printf(" %s median %.3f p95 %.3f p99 %.3f ms", t == &cpu ? "CPU" : "wall", q(50), q(95),
                   q(99));
        }
        puts("");
    }
};

// For applications that look through many pages every frame, compare a
// compact caller-owned index to the allocation-free single-page helper.
void benchmarkPages(std::span<const Crown> samples) {
    constexpr int west = 2800 / 128, south = 1000 / 128, side = 33, n = side * side;
    constexpr auto id = [](unsigned i) { return (south + i / side) * 320 + west + i % side; };
    std::array<uint32_t, n + 1> begin{};
    std::array<unsigned, n> order{};
    for (unsigned i = 0; i < n; ++i) {
        order[i] = i;
    }
    std::mt19937 rng(3472);
    Timing results[3];
    for (int j = -3; j < 99; ++j) {
        std::shuffle(order.begin(), order.end(), rng);
        for (int method = 0; method < 3; ++method) {
            auto cpu = std::clock();
            auto start = Clock::now();
            uint32_t count = 0;
            if (method == 0) {
                for (unsigned i = 0; i < n; ++i) {
                    begin[i] = count;
                    count += crownPage(samples, id(i)).size();
                }
                begin[n] = count;
            } else if (method == 1) {
                for (unsigned i : order) {
                    count += crownPage(samples, id(i)).size();
                }
            } else {
                for (unsigned i : order) {
                    count += begin[i + 1] - begin[i];
                }
            }
            double elapsed =
                std::chrono::duration<double, std::micro>(Clock::now() - start).count();
            double us = 1e6 * (std::clock() - cpu) / CLOCKS_PER_SEC;
            if (count != samples.size()) {
                throw std::runtime_error("Page lookup mismatch");
            }
            if (j >= 0) {
                results[method].wall.push_back(elapsed);
                results[method].cpu.push_back(us);
            }
        }
    }
    printf("%d pages, %zu B optional index, microseconds per pass\n", n, sizeof begin);
    int method = 0;
    for (const char *name : {"build index", "binary queries", "index queries"}) {
        auto &v = results[method++].wall;
        std::sort(v.begin(), v.end());
        printf("%14s wall median %.3f p95 %.3f p99 %.3f µs\n", name, v[49], v[93], v[97]);
    }
}
} // namespace

int main() try {
    auto samples = readCrowns();
    size_t n = samples.size(), bytes = n * sizeof(Crown);
    std::vector<uint8_t> delta(bytes);
    int x = 0, y = 0;
    for (size_t i = 0; i < n; ++i) {
        auto c = samples[i];
        auto dx = uint16_t(c.x - x), dy = uint16_t(c.y - y);
        x = c.x;
        y = c.y;
        delta[i] = uint8_t(dx);
        delta[i + n] = uint8_t(dx >> 8);
        delta[i + 2 * n] = uint8_t(dy);
        delta[i + 3 * n] = uint8_t(dy >> 8);
        delta[i + 4 * n] = c.height;
        delta[i + 5 * n] = c.radius;
    }
    std::vector<uint8_t> compressed(ZSTD_compressBound(bytes));
    auto z = ZSTD_createCCtx();
    if (!z) {
        throw std::runtime_error("Compressor");
    }
    ZSTD_CCtx_setParameter(z, ZSTD_c_checksumFlag, 1);
    ZSTD_CCtx_setParameter(z, ZSTD_c_compressionLevel, 6);
    auto packed = ZSTD_compress2(z, compressed.data(), compressed.size(), delta.data(), bytes);
    ZSTD_freeCCtx(z);
    if (ZSTD_isError(packed)) {
        throw std::runtime_error("Compress failed");
    }
    save("bench.raw", samples.data(), bytes);
    save("bench.zst", compressed.data(), packed);
    Timing records[3];
    for (int r = -3; r < 99; ++r) {
        for (int k = 0; k < 3; ++k) {
            int method = (k + r + 3) % 3;
            auto cpu = std::clock();
            auto start = Clock::now();
            std::vector<Crown> out;
            if (method == 0) {
                out = readCrowns();
            } else {
                out.resize(n);
                if (method == 1) {
                    read("bench.raw", out.data(), bytes);
                } else {
                    auto input = std::make_unique_for_overwrite<uint8_t[]>(packed);
                    auto d = std::make_unique_for_overwrite<uint8_t[]>(bytes);
                    read("bench.zst", input.get(), packed);
                    if (ZSTD_decompress(d.get(), bytes, input.get(), packed) != bytes) {
                        throw std::runtime_error("Bad delta data");
                    }
                    uint16_t a = 0, b = 0;
                    for (size_t i = 0; i < n; ++i) {
                        a += d[i] + (d[i + n] << 8);
                        b += d[i + 2 * n] + (d[i + 3 * n] << 8);
                        out[i] = {a, b, d[i + 4 * n], d[i + 5 * n]};
                    }
                }
            }
            auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
            auto ms = 1000. * (std::clock() - cpu) / CLOCKS_PER_SEC;
            if (out.size() != n || memcmp(out.data(), samples.data(), bytes)) {
                throw std::runtime_error("Bad reconstructed rows");
            }
            if (r >= 0) {
                records[method].wall.push_back(elapsed);
                records[method].cpu.push_back(ms);
            }
        }
    }
    auto f = fopen("assets/olden.efc", "rb");
    if (!f) {
        throw std::runtime_error("Missing primary asset");
    }
    fseek(f, 0, SEEK_END);
    records[0].print("engine", ftell(f));
    fclose(f);
    records[1].print("raw lower bound", bytes);
    records[2].print("delta planar", packed);
    remove("bench.raw");
    remove("bench.zst");
    benchmarkPages(samples);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
