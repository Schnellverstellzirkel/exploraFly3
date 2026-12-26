#include "farming.hpp"
#include "plots_data.hpp"
#include <cstdio>
#include <zstd.h>

namespace {
using namespace farm;
using namespace fly::plots;
static_assert(N == extent && pitch == 2);

struct Sample {
    V3 colour{};
    double coverage{};
};

Sample evaluate(const Fields &field, std::span<const Albedo> model, int x, int y) {
    int k = N * y + x;
    if (!field.confidence[k]) {
        return {};
    }
    int margin = std::min({x, y, N - x - 1, N - y - 1});
    if (margin < gutter * pitch) {
        return {};
    }
    int u = x / 10, v = y / 10;
    std::array<int, 9> roots{};
    std::array<Average, 9> estimates{};
    int count = 0;
    for (int j = v - 1; j <= v + 1; j++) {
        for (int i = u - 1; i <= u + 1; i++) {
            int sample = field.lookup[j * side + i];
            if (sample < 0) {
                continue;
            }
            auto &c = field.cores[sample];
            if (c.face != field.face[k] || !model[sample].mass) {
                continue;
            }
            int dx = 10 * i + 5 - x, dy = 10 * j + 5 - y;
            double radius = (dx - .5) * (dx - .5) + (dy - .5) * (dy - .5);
            if (radius >= 225.) {
                continue;
            }
            bool clear = true;
            int steps = std::max(std::abs(dx), std::abs(dy));
            for (int s = 1; s < steps; s++) {
                int m = k + (dy * s / steps) * N + (dx * s / steps);
                if (field.face[m] != c.face) {
                    clear = false;
                    break;
                }
            }
            if (!clear) {
                continue;
            }
            double kernel = 1. - radius / 225.;
            int n = 0;
            while (n < count && roots[n] != c.group) {
                ++n;
            }
            if (n == count) {
                roots[count++] = c.group;
            }
            estimates[n].add(model[sample].value, kernel * kernel * c.purity);
        }
    }
    Average area;
    double support = 0.;
    for (int n = 0; n < count; n++) {
        // Square accumulated label weights, preserving smooth interior
        // response and a sharper transition between competing fields.
        const auto &estimate = estimates[n];
        area.add(estimate.mean(), estimate.mass * estimate.mass);
        support += estimate.mass;
    }
    double mask = field.confidence[k] * (1. / 255.) * source::smooth(.025f, .38f, float(support)) *
                  source::smooth(gutter * pitch, 64, float(margin));
    return {area.mean() * mask, mask};
}

using Moment = std::array<uint16_t, 4>;
using Pyramid = std::array<Map<Moment>, levels>;

Pyramid reconstruct(const Fields &field, std::span<const Albedo> model) {
    Pyramid images;
    constexpr int n = N / pitch;
    auto &cells = images[0];
    cells.resize(n * n);
    double cover = 0;
    int clipped = 0;
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            int k = 2 * j * N + 2 * i;
            const auto *row = &field.confidence[k];
            if (!(row[0] | row[1] | row[N] | row[N + 1])) {
                continue;
            }
            Sample sum{};
            for (int y = 2 * j; y < 2 * j + 2; ++y) {
                for (int x = 2 * i; x < 2 * i + 2; ++x) {
                    Sample s = evaluate(field, model, x, y);
                    sum.coverage += s.coverage;
                    sum.colour += s.colour;
                }
            }
            cover += sum.coverage;
            V3 mapped = sum.colour / reflectanceRange;
            auto q = [&](double value) {
                clipped += value < 0 || value > 4;
                return uint16_t(std::clamp(value * .25, 0., 1.) * 65535. + .5);
            };
            cells[j * n + i] = {q(mapped.x), q(mapped.y), q(mapped.z), q(sum.coverage)};
        }
    }
    printf("Managed coverage %.0f square metres, %d clipped channels\n", cover, clipped);
    for (int mip = 1; mip < levels; ++mip) {
        int w = n >> mip;
        auto &parent = images[mip];
        parent.resize(w * w);
        for (int y = 0; y < w; ++y) {
            for (int x = 0; x < w; ++x) {
                auto *p = &images[mip - 1][y * 4 * w + 2 * x];
                for (int i = 0; i < 4; i++) {
                    parent[y * w + x][i] =
                        (p[0][i] + p[1][i] + p[2 * w][i] + p[2 * w + 1][i] + 2) >> 2;
                }
            }
        }
    }
    return images;
}

std::unique_ptr<Atlas> pack(const Pyramid &images) {
    auto atlas = std::make_unique<Atlas>();
    atlas->header = signature;
    for (int mip = 0; mip < levels; ++mip) {
        const auto &src = images[mip];
        int len = (N / pitch) >> mip, stride = width >> mip, margin = gutter >> mip;
        for (int y = 0; y < len; ++y) {
            for (int x = 0; x < len; ++x) {
                const auto &in = src[y * len + x];
                if (!in[3]) {
                    continue;
                }
                // Keep at least one full texel of zero on every border at
                // every level, including the coarsest 16 m filter aperture.
                bool found = false;
                for (auto bounds : charts) {
                    if (!bounds.contains(x, y, mip)) {
                        continue;
                    }
                    int u = x - (bounds.x >> mip), v = y - (bounds.y >> mip);
                    if (u < margin || v < margin || u + margin >= (bounds.w >> mip) ||
                        v + margin >= (bounds.h >> mip)) {
                        throw std::runtime_error("Expand farm chart border");
                    }
                    auto &out =
                        atlas->texels[mipOffset(mip) + v * stride + u + (bounds.offset >> mip)];
                    for (int c = 0; c < 4; c++) {
                        out[c] = uint8_t((in[c] + 128) / 257);
                    }
                    found = true;
                }
                if (!found) {
                    throw std::runtime_error("Field outside measured farm charts");
                }
            }
        }
    }
    printf("%dx%d atlas, %zu bytes with mips\n", width, height, sizeof(atlas->texels));
    return atlas;
}

void save(const Atlas &data, const char *path) {
    auto atlas = std::as_bytes(std::span(&data, 1));
    std::vector<char> packed(ZSTD_compressBound(atlas.size_bytes()));
    std::unique_ptr<ZSTD_CCtx, decltype(&ZSTD_freeCCtx)> z(ZSTD_createCCtx(), &ZSTD_freeCCtx);
    if (!z || ZSTD_isError(ZSTD_CCtx_setParameter(z.get(), ZSTD_c_checksumFlag, 1)) ||
        ZSTD_isError(ZSTD_CCtx_setParameter(z.get(), ZSTD_c_compressionLevel, 19))) {
        throw std::runtime_error("Can't set up atlas compression");
    }
    auto size =
        ZSTD_compress2(z.get(), packed.data(), packed.size(), atlas.data(), atlas.size_bytes());
    if (ZSTD_isError(size)) {
        throw std::runtime_error("Can't pack atlas");
    }
    std::ofstream out(path, std::ios::binary);
    out.write(packed.data(), size);
    out.close();
    if (!out) {
        throw std::runtime_error("Can't write atlas");
    }
    printf("%s %zu bytes compressed\n", path, size);
}
} // namespace

int main(int argc, char **argv) try {
    TIFFSetWarningHandler(nullptr);
    if (argc != 2) {
        throw std::runtime_error("usage: plots-build OUTPUT.zst");
    }
    Fields field;
    field.connect();
    int groups = field.group(.28f, 12);
    auto model = predict(field);
    printf("%zu masked spectral sites, %d groups\n", field.cores.size(), groups);
    auto images = reconstruct(field, model);
    save(*pack(images), argv[1]);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
