// Preintegrate the radiometric response of a scanned pasture surface.
// Grass Ground by Charlotte Baglioni / Poly Haven, CC0. Source in tools/regions.
#include "regional-source.hpp"
#include "regional-ripples.hpp"
#include "regional-sward.hpp"
#include <string_view>
#include <cstdio>
#include <jpeglib.h>
#include <zstd.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {
constexpr int N = 1024;
using Plane = std::vector<uint8_t>;

Plane read(const char *path) {
    auto file = std::fopen(path, "rb");
    if (!file) {
        throw std::runtime_error("Missing grass scan");
    }
    jpeg_decompress_struct d{};
    jpeg_error_mgr errors;
    d.err = jpeg_std_error(&errors);
    jpeg_create_decompress(&d);
    jpeg_stdio_src(&d, file);
    jpeg_read_header(&d, true);
    d.out_color_space = JCS_RGB;
    jpeg_start_decompress(&d);
    if (d.output_width != N || d.output_height != N || d.output_components != 3) {
        throw std::runtime_error("Expected 1K grass channels");
    }
    Plane out(3 * N * N);
    for (int y = N - 1; y >= 0; --y) {
        auto row = out.data() + 3 * N * y;
        if (!jpeg_read_scanlines(&d, &row, 1)) {
            throw std::runtime_error("Short grass scan");
        }
    }
    jpeg_finish_decompress(&d);
    jpeg_destroy_decompress(&d);
    std::fclose(file);
    return out;
}

double linear(double u) {
    return u <= .04045 ? u / 12.92 : std::pow((u + .055) / 1.055, 2.4);
}

void write(const char *path, const Plane &data) {
    std::unique_ptr<ZSTD_CCtx, decltype(&ZSTD_freeCCtx)> c(ZSTD_createCCtx(), ZSTD_freeCCtx);
    if (!c || ZSTD_isError(ZSTD_CCtx_setParameter(c.get(), ZSTD_c_checksumFlag, 1)) ||
        ZSTD_isError(ZSTD_CCtx_setParameter(c.get(), ZSTD_c_compressionLevel, 9))) {
        throw std::runtime_error("Grass codec initialization failed");
    }
    Plane out(ZSTD_compressBound(data.size()));
    auto size = ZSTD_compress2(c.get(), out.data(), out.size(), data.data(), data.size());
    if (ZSTD_isError(size)) {
        throw std::runtime_error("Grass encode failed");
    }
    auto file = std::fopen(path, "wb");
    if (!file || std::fwrite(out.data(), 1, size, file) != size || std::fclose(file)) {
        throw std::runtime_error("Cannot save grass");
    }
    std::printf("Surface · %zu packed bytes, %zu bytes on GPU\n", size, data.size());
}

using Sample = std::array<double, 4>;

constexpr int pad = 64, overlap = 128, size = 512 + overlap + 2 * pad;

std::vector<float> lowpass(const std::vector<float> &input, int radius) {
    std::vector<float> z = input, temp(size * size);
    for (int k = 0; k < 6; ++k) {
        for (int j = 0; j < size; ++j) {
            double sum = 0.;
            for (int i = 0; i < 2 * radius; ++i) {
                sum += z[j * size + i];
            }
            for (int i = radius; i < size - radius; ++i) {
                sum += z[j * size + i + radius];
                temp[i * size + j] = float(sum / (2. * radius + 1.));
                sum -= z[j * size + i - radius];
            }
        }
        z.swap(temp);
    }
    return z;
}

template <class F> void wrap(F append) {
    constexpr int n = 512;
    auto weight = [](int x) {
        double t = std::clamp(double(x) / overlap, 0., 1.);
        return t * t * (3. - 2. * t);
    };
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            int p = i + n * j;
            for (int y = 0; y < 2; ++y) {
                for (int x = 0; x < 2; ++x) {
                    double w = (x ? 1. - weight(i) : weight(i)) * (y ? 1. - weight(j) : weight(j));
                    if (w == 0.) {
                        continue;
                    }
                    int q = pad + i + x * n + (pad + j + y * n) * size;
                    append(p, q, w);
                }
            }
        }
    }
}

// Open Scottish National LiDAR DTM/DSM pair for NG2505, Isle of Canna.
// Ground residual above the 10–30 m reconstruction scale plus canopy relief.
std::vector<Sample> meadow(const char *terrain, const char *surface) {
    using regional::readSurvey;
    constexpr int n = 512;
    auto d = readSurvey<float>(terrain, 2000, 1931, 608, 160, size, size);
    auto s = readSurvey<float>(surface, 2000, 2000, 608, 160, size, size);
    // Three 17-cell box filters give sigma = 4.24 m, suppressing the slopes
    // resolved by the terrain grid. Only valid convolution values are used.
    auto z = lowpass(d.z, 8);
    // Periodize before differentiating. This way the surface derivatives
    // and horizons also match where texture coordinates wrap.
    std::vector<double> height(n * n), intercept(n * n);
    wrap([&](int p, int q, double w) {
        if (!(std::abs(s.z[q] - d.z[q]) < 5. && d.z[q] > 0. && z[q] > 0.)) {
            throw std::runtime_error("Invalid pasture sample");
        }
        double h = std::max(0., double(s.z[q] - d.z[q]));
        height[p] += w * (d.z[q] - z[q] + h);
        // FAO-56 grass LAI = 24 h. Isotropic projection at zenith.
        intercept[p] += w * (1. - std::exp(-.5 * 24. * h));
    });
    auto at = [&](int i, int j) { return height[((j + n) % n) * n + (i + n) % n]; };
    std::vector<Sample> field(n * n);
    double slope2 = 0., sky = 0., foliage = 0.;
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            int p = j * n + i;
            // One metre apart at 50 cm sampling. Reverse the OS grid rows
            // when mapping both the normals and the texture to north-up.
            double sx = at(i - 1, j) - at(i + 1, j), sy = at(i, j + 1) - at(i, j - 1);
            // Horizontal sky irradiance visible above eight local horizons.
            double visibility = 0.;
            for (int y = -1; y <= 1; ++y) {
                for (int x = -1; x <= 1; ++x) {
                    if (!x && !y) {
                        continue;
                    }
                    double horizon = 0.;
                    for (int step = 1; step <= 16; ++step) {
                        horizon =
                            std::max(horizon, (at(i + step * x, j + step * y) - height[p]) / step);
                    }
                    visibility += .125 / (1. + 4. * horizon * horizon / (x * x + y * y));
                }
            }
            double a = intercept[p];
            // Integrated visible radiance and chromatic contrast of the
            // two grass endmembers. Normalize the means in pack().
            double y = std::lerp(.05552769, .04206914, a) * visibility;
            field[(n - 1 - j) * n + i] = {sx * y, sy * y, y, std::lerp(-.11007679, .08290772, a)};
            slope2 += sx * sx + sy * sy;
            sky += visibility;
            foliage += a;
        }
    }
    std::printf("Canna · RMS residual slope %.4f · visible sky %.4f · intercepted %.4f\n",
                std::sqrt(slope2) / (n), sky / (n * n), foliage / (n * n));
    return field;
}

void pack(Plane &data, std::vector<Sample> samples, int start, bool paired = false) {
    Sample avg{};
    for (auto &s : samples) {
        for (int c = 0; c < 4; ++c) {
            avg[c] += s[c] / double(samples.size());
        }
    }
    if (!paired) {
        std::printf("Surface · linear mean %.6f, relative green %.6f\n", avg[2], avg[3]);
    }
    double maxError = 0.;
    size_t clipped = 0, base = data.size();
    for (int n = start; n > 0; n /= 2) {
        if (n < start) {
            for (int j = 0; j < n; ++j) {
                for (int i = 0; i < n; ++i) {
                    int q = 2 * (j * 2 * n + i);
                    Sample out{};
                    for (int k = 0; k < 4; ++k) {
                        out[k] = .25 * (samples[q][k] + samples[q + 1][k] + samples[q + 2 * n][k] +
                                        samples[q + 2 * n + 1][k]);
                    }
                    samples[j * n + i] = out;
                }
            }
        }
        if (n > 512) {
            continue;
        }
        double mean = 0.;
        auto push = [&](double v) {
            auto code = std::lround(v);
            clipped += code < 0 || code > 255;
            data.push_back(uint8_t(std::clamp(code, 0l, 255l)));
        };
        for (int i = 0; i < n * n; ++i) {
            auto &s = samples[i];
            if (paired) {
                for (auto component : s) {
                    push(128. + 192. * component);
                }
                continue;
            }
            push(128. + 128. * (s[0] - avg[0]) / avg[2]);
            push(128. + 128. * (s[1] - avg[1]) / avg[2]);
            push(96. * s[2] / avg[2]);
            mean += data.back() / (96. * n * n);
            push(128. + 384. * (s[3] - avg[3]));
        }
        if (!paired) {
            maxError = std::max(maxError, std::abs(mean - 1.));
        }
    }
    std::printf("All mips · %.6f maximum mean light drift · %zu/%zu channels clipped\n", maxError,
                clipped, data.size() - base);
    if (maxError > .0053 || clipped > (data.size() - base) / 1000) {
        throw std::runtime_error("Pasture packing outside tolerance");
    }
}

std::vector<Sample> ripples(const char *file) {
    regional::Ripples bed;
    bed.evolve();
    constexpr auto n = regional::Ripples::side;
    static_assert(n == 512);
    // USGS 3DEP 1 metre DTM on a ridge of Great Sand Dunes, Colorado.
    auto d = regional::readSurvey<float>(file, 10012, 10012, 2750, 1577, size, size);

    // A Gaussian of the heights lets sharp crests cast false shadows when
    // transferred onto unbroken slopes. Compare tangent slopes instead,
    // with range weights that preserve actual discontinuities of the normal.
    struct Gradient {
        float x, y;
    };

    std::vector<Gradient> g(size * size), detail(n * n);
    for (int j = 1; j < size - 1; ++j) {
        for (int i = 1; i < size - 1; ++i) {
            int p = j * size + i;
            if (!(d.z[p] > 0.)) {
                throw std::runtime_error("Missing dune elevation");
            }
            g[p] = {.5f * (d.z[p - 1] - d.z[p + 1]), .5f * (d.z[p + size] - d.z[p - size])};
        }
    }
    constexpr int radius = 10;
    std::array<float, 2 * radius + 1> spatial{};
    for (int r = -radius; r <= radius; ++r) {
        spatial[r + radius] = std::exp(-float(r * r) / 60.f);
    }
    double steep = 0.;
    wrap([&](int p, int q, double amount) {
        auto a = g[q];
        float u = 0., v = 0., total = 0.;
        for (int j = -radius; j <= radius; ++j) {
            for (int i = -radius; i <= radius; ++i) {
                auto b = g[q + j * size + i];
                float dx = a.x - b.x, dy = a.y - b.y;
                // Rational range kernel with half-width close to 7 degrees.
                float rho = 1.f + (dx * dx + dy * dy) / (.19f * .19f);
                float w = spatial[i + radius] * spatial[j + radius] / (rho * rho);
                u += w * dx;
                v += w * dy;
                total += w;
            }
        }
        detail[p].x += float(amount * u / total);
        detail[p].y += float(amount * v / total);
        steep = std::max(steep, double(std::hypot(u, v) / total));
    });
    std::printf("Dune maximum residual %.4f\n", steep);
    std::vector<Sample> samples(n * n);
    auto at = [&](int i, int j) { return bed.z[bed.cell(i, j)]; };
    double slope2 = 0.;
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            double x = .5 * (at(i - 1, j) - at(i + 1, j)), y = .5 * (at(i, j - 1) - at(i, j + 1));
            auto [u, v] = detail[(n - 1 - j) * n + i];
            samples[j * n + i] = {x, y, u, v};
            slope2 += u * u + v * v;
        }
    }
    std::printf("Great Sand Dunes · RMS residual slope %.4f\n", std::sqrt(slope2) / n);
    return samples;
}

std::vector<Sample> cliff(const char *path) {
    constexpr int n = 512;
    constexpr double dx = 256. / n, dy = 80. / n;
    std::vector<float> z(n * n);
    auto file = std::fopen(path, "rb");
    if (!file || std::fread(z.data(), sizeof(float), z.size(), file) != z.size() ||
        std::fclose(file)) {
        throw std::runtime_error("Missing vertical LiDAR patch");
    }

    struct Offset {
        int x, y;
        double scale;
    };

    std::array<std::array<Offset, 9>, 12> steps{};
    constexpr double radii[]{.5, 1., 1.5, 2.5, 4., 6., 9., 13., 16.};
    for (size_t a = 0; a < steps.size(); ++a) {
        double rad = 2. * std::numbers::pi * a / steps.size();
        for (size_t b = 0; b < steps[a].size(); ++b) {
            int x = int(std::lround(std::cos(rad) * radii[b] / dx));
            int y = int(std::lround(std::sin(rad) * radii[b] / dy));
            steps[a][b] = {x, y, 1. / std::hypot(x * dx, y * dy)};
        }
    }
    auto at = [&](int i, int j) { return z[(j & (n - 1)) * n + (i & (n - 1))]; };
    std::vector<Sample> samples(n * n);
    double slope2 = 0., sky = 0.;
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            double a = (at(i - 1, j) - at(i + 1, j)) / (2. * dx);
            double b = (at(i, j - 1) - at(i, j + 1)) / (2. * dy);
            double elevation = at(i, j), visibility = 0.;
            for (auto &ray : steps) {
                double horizon = 0.;
                for (auto q : ray) {
                    horizon = std::max(horizon, (at(i + q.x, j + q.y) - elevation) * q.scale);
                }
                visibility += 1. / (1. + horizon * horizon);
            }
            visibility /= steps.size();
            slope2 += a * a + b * b;
            sky += visibility;
            samples[j * n + i] = {a * visibility * .25, b * visibility * .25, visibility,
                                  elevation / 36.};
        }
    }
    std::printf("Vertical LiDAR · RMS slope %.4f · visibility %.5f\n", std::sqrt(slope2) / n,
                sky / (n * n));
    return samples;
}
} // namespace

int main(int argc, char **argv) try {
    if (argc == 5 && std::string_view(argv[1]) == "cliff") {
        Plane data;
        pack(data, cliff(argv[2]), 512);
        // The global 80 m contact map occupies the spare alpha channel.
        // It is independent of the periodic wall coordinates in RGB.
        Plane heights(512 * 512);
        auto file = std::fopen(argv[3], "rb");
        if (!file || std::fread(heights.data(), 1, heights.size(), file) != heights.size() ||
            std::fclose(file)) {
            throw std::runtime_error("Missing sediment contacts");
        }
        for (size_t i = 0; i < heights.size(); ++i) {
            data[4 * i + 3] = heights[i];
        }
        write(argv[4], data);
        return 0;
    }
    bool desert = argc == 7 && std::string_view(argv[1]) == "ripples";
    if (argc != 7) {
        return 2;
    }
    TIFFSetWarningHandler(nullptr);
    auto channels = argv + (desert ? 3 : 1);
    auto rgb = read(channels[0]), normal = read(channels[1]), ao = read(channels[2]);
    // The projected slopes are weighted by outgoing diffuse radiance and
    // averaged *before* normalizing. This preserves first-order light response.
    std::vector<Sample> samples(N * N);
    for (int i = 0; i < N * N; i++) {
        int p = 3 * i;
        double r = linear(rgb[p] / 255.), g = linear(rgb[p + 1] / 255.),
               b = linear(rgb[p + 2] / 255.);
        double l = (.2126 * r + .7152 * g + .0722 * b) * (ao[p] / 255.);
        double scale = l / std::max(32., normal[p + 2] - 127.5);
        samples[i] = {(normal[p] - 127.5) * scale, (normal[p + 1] - 127.5) * scale, l,
                      (g - r) / std::max(.0001, g + r)};
    }
    Plane data;
    if (desert) {
        pack(data, ripples(argv[2]), 512, true);
    }
    if (!desert) {
        regional::sward::Canopy field;
        field.grow();
        field.integrate(samples);
    }
    pack(data, std::move(samples), N);
    if (!desert) {
        pack(data, meadow(argv[4], argv[5]), 512);
    }
    write(argv[6], data);
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
