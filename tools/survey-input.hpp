#pragma once
#include <tiffio.h>
#include <algorithm>
#include <array>
#include <memory>
#include <cmath>
#include <string>
#include <stdexcept>
#include <utility>
#include <vector>

// The only inputs here are the specified public elevation and band samples.
// Array rows increase northwards. World coordinates use metres in UTM 32.
namespace source {
constexpr int N = 4096, oldX = 379200, oldY = 6845000, fjordX = 397000, fjordY = 6879200;
constexpr int lidarX = 382000, lidarY = 6846000;

template <class T>
void tile(const std::string &path, int size, int side, int left, int top, int right, int bottom,
          auto write) {
    std::unique_ptr<TIFF, decltype(&TIFFClose)> f(TIFFOpen(path.c_str(), "r"), &TIFFClose);
    if (!f) {
        throw std::runtime_error("Can't read " + path);
    }
    uint32_t cols{}, rows{}, tw{}, th{};
    uint16_t bits{}, fmt{}, samples{};
    TIFFGetField(f.get(), TIFFTAG_IMAGEWIDTH, &cols);
    TIFFGetField(f.get(), TIFFTAG_IMAGELENGTH, &rows);
    TIFFGetField(f.get(), TIFFTAG_TILEWIDTH, &tw);
    TIFFGetField(f.get(), TIFFTAG_TILELENGTH, &th);
    TIFFGetField(f.get(), TIFFTAG_BITSPERSAMPLE, &bits);
    TIFFGetFieldDefaulted(f.get(), TIFFTAG_SAMPLEFORMAT, &fmt);
    TIFFGetFieldDefaulted(f.get(), TIFFTAG_SAMPLESPERPIXEL, &samples);
    if (cols != unsigned(size) || rows != cols || tw != unsigned(side) || th != tw ||
        samples != 1 || bits != 8 * sizeof(T) ||
        fmt != (sizeof(T) == 2 ? SAMPLEFORMAT_UINT : SAMPLEFORMAT_IEEEFP)) {
        throw std::runtime_error("Unrecognized layout " + path);
    }
    std::vector<T> buffer(side * side);
    for (int y = top / side * side; y < std::min(bottom, size); y += side) {
        for (int x = left / side * side; x < std::min(right, size); x += side) {
            if (TIFFReadTile(f.get(), buffer.data(), x, y, 0, 0) !=
                tsize_t(buffer.size() * sizeof(T))) {
                throw std::runtime_error("Truncated " + path);
            }
            for (int j = std::max(top, y); j < std::min({size, bottom, y + side}); ++j) {
                int start = std::max(x, left);
                int count = std::min({size, x + side, right}) - start;
                write(start, j, buffer.data() + side * (j - y) + start - x, count);
            }
        }
    }
}

using Raster = std::vector<float>;

struct Canopy {
    Raster cover, ground;

    Canopy(std::string prefix = ".cache/relief/olden") : cover(N * N), ground(N * N) {
        for (int j = 0; j < 2; ++j) {
            for (int i = 0; i < 2; ++i) {
                auto base = prefix + char('0' + i) + char('0' + j);
                for (auto *grid : {&ground, &cover}) {
                    tile<float>(base + (grid == &ground ? "-DTM.tif" : "-DOM.tif"), 2048, 128, 0, 0,
                                2048, 2048, [&](int x, int y, const float *row, int n) {
                                    std::copy_n(
                                        row, n,
                                        &(*grid)[N * (2048 * (j + 1) - 1 - y) + 2048 * i + x]);
                                });
                }
            }
        }
        for (int i = 0; i < N * N; i++) {
            float v = cover[i] - ground[i];
            cover[i] = v >= 0 && v < 45 ? v : 0;
        }
    }
};

using Band = std::vector<uint16_t>;

struct Spectra {
    int west, south;
    Band green, red, nir, swir;

    // Alternate mosaics use the same 10 m cell centres in south-to-north row order.
    Spectra(int x, int y, Band g, Band r, Band ir, Band sw)
        : west(x - 5 * N), south(y - 5 * N), green(std::move(g)), red(std::move(r)),
          nir(std::move(ir)), swir(std::move(sw)) {
        if (green.size() != N * N || swir.size() != N * N || red.size() != nir.size() ||
            (!red.empty() && red.size() != N * N)) {
            throw std::runtime_error("Invalid spectral dimensions");
        }
    }

    // The early-summer snow pass only requires green and SWIR.
    Spectra(int x, int y, bool june = false) : west(x - 5 * N), south(y - 5 * N) {
        auto file = [june](const char *zone, const char *band) {
            std::string prefix = june ? ".cache/geology/snow/S2B_" : ".cache/sentinel/S2A_";
            return prefix + zone + (june ? "_20180608_1_L2A-" : "_20180726_1_L2A-") + band +
                   ".tif";
        };
        // B11 is registered to 20 m samples. Reconstruct at 10 m pixel
        // centres, preserving the half-cell phase on both axes.
        auto load = [&](Band &b, const char *band, int pitch) {
            int w = 109800 / pitch;
            int first = (west - 300000) / pitch;
            int top = (6900000 - south - N * 10) / pitch;
            int m = N * 10 / pitch;
            std::string path = file("32VLP", band);
            Band source(m * m);
            tile<uint16_t>(path, w, 1024, first, top, first + m, top + m,
                           [&](int i, int j, const uint16_t *row, int n) {
                               std::copy_n(row, n, &source[(top + m - 1 - j) * m + i - first]);
                           });
            if (first + m > w) {
                // Adjacent granule in the same overpass, 9.84 km overlap.
                int shift = (399960 - 300000) / pitch;
                std::string east = file("32VMP", band);
                tile<uint16_t>(east, w, 1024, 0, top, first + m - shift, top + m,
                               [&](int i, int j, const uint16_t *row, int n) {
                                   auto p = &source[(top + m - 1 - j) * m + i + shift - first];
                                   for (int a = 0; a < n; ++a) {
                                       int overlap = w - shift;
                                       int f = std::min(overlap, i + a);
                                       if (row[a]) {
                                           p[a] = p[a] ? (row[a] * f + p[a] * (overlap - f) +
                                                          overlap / 2) /
                                                             overlap
                                                       : row[a];
                                       }
                                   }
                               });
            }
            if (pitch == 10) {
                b = std::move(source);
                return;
            }
            b.resize(N * N);
            for (int j = 0; j < N; ++j) {
                for (int i = 0; i < N; ++i) {
                    int a = i / 2, c = j / 2;
                    int u = std::clamp(a + (i % 2 ? 1 : -1), 0, m - 1),
                        v = std::clamp(c + (j % 2 ? 1 : -1), 0, m - 1);
                    int p = 9 * source[c * m + a] + 3 * source[c * m + u] + 3 * source[v * m + a] +
                            source[v * m + u];
                    b[j * N + i] = uint16_t((p + 8) / 16);
                }
            }
        };
        load(green, "B03", 10);
        if (!june) {
            load(red, "B04", 10);
            load(nir, "B08", 10);
        }
        load(swir, "B11", 20);
    }

    int at(int e, int n) const { return (n - south) / 10 * N + (e - west) / 10; }
};

inline float clamp(float x) {
    return std::clamp(x, 0.f, 1.f);
}

inline float smooth(float a, float b, float x) {
    x = clamp((x - a) / (b - a));
    return x * x * (3 - 2 * x);
}

inline float index2(int a, int b) {
    return float(a - b) / std::max(a + b, 1);
}
} // namespace source
