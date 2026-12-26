#include "flightdeckpaths.hpp"
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <utility>

using namespace fly::deck;
using paths::Dot;

namespace {
using Clock = std::chrono::steady_clock;

struct Baseline {
    int x{Type::pitch}, y{}, w{}, h{};
    float radius{};
    std::vector<uint8_t> sheet;

    // A polyline is the union of round-ended strokes. Visit only each
    // short segment's inflated bounds and retain the strongest coverage.
    void stroke(Dot a, Dot b) {
        float dx = b.x - a.x, dy = b.y - a.y;
        float inv = 1.f / std::max(1e-8f, dx * dx + dy * dy);
        float edge = radius + .5f;
        int left = std::max(0, int(std::min(a.x, b.x) - edge));
        int right = std::min(w, int(std::max(a.x, b.x) + edge + 1));
        int top = std::max(0, int(std::min(a.y, b.y) - edge));
        int bottom = std::min(h, int(std::max(a.y, b.y) + edge + 1));
        for (int j = top; j < bottom; j++) {
            auto row = sheet.data() + (j + y) * Type::pitch + x;
            float v = j + .5f - a.y;
            for (int i = left; i < right; i++) {
                float u = i + .5f - a.x;
                float t = std::clamp((u * dx + v * dy) * inv, 0.f, 1.f);
                float rx = u - dx * t, ry = v - dy * t;
                float d2 = rx * rx + ry * ry;
                if (d2 < edge * edge) {
                    auto ink = uint8_t(255.f * std::min(edge - std::sqrt(d2), 1.f) + .5f);
                    row[i] = std::max(row[i], ink);
                }
            }
        }
    }

    void curve(Dot a, Dot control, Dot b) {
        // For a quadratic the maximum deviation from a chord is bounded
        // by |a-2c+b|/(4n²). Keep the chord error below 0.06 px.
        float x2 = a.x - 2 * control.x + b.x;
        float y2 = a.y - 2 * control.y + b.y;
        int n = 1 + int(std::sqrt((std::abs(x2) + std::abs(y2)) / .24f));
        Dot prev = a;
        for (int i = 1; i <= n; ++i) {
            float t = float(i) / n, s = 1 - t;
            Dot p{s * s * a.x + 2 * s * t * control.x + t * t * b.x,
                  s * s * a.y + 2 * s * t * control.y + t * t * b.y};
            stroke(prev, p);
            prev = p;
        }
    }
};

template <int N> struct Samples {
    static_assert(N >= 8 && std::has_single_bit(unsigned(N)));

    struct Mask {
        uint64_t word[N * N / 64]{};
    };

    int x{Type::pitch}, y{}, w{}, h{};
    float radius{};
    std::vector<uint8_t> sheet;
    std::vector<Mask> glyph;
    Dot points[N * N]{};

    Samples() {
        // One sample per 2D stratum, and per 1D substratum on both axes.
        // Odd multipliers permute a power-of-two grid. A second resolution
        // tests sensitivity to the particular quadrature.
        for (int i = 0; i < N * N; ++i) {
            int u = i % N, v = i / N;
            points[i] = {float(u * N + (13 * v + 7 * u) % N + .5f) / (N * N),
                         float(v * N + (17 * u + 5 * v) % N + .5f) / (N * N)};
        }
    }

    void prepare(const float (&)[paths::rowCount]) { glyph.resize(size_t(h) * h); }

    void stroke(Dot a, Dot b) {
        if (w > h) {
            std::abort();
        }
        float dx = b.x - a.x, dy = b.y - a.y, inv = 1.f / std::max(1e-10f, dx * dx + dy * dy);
        int x0 = std::max(0, int(std::min(a.x, b.x) - radius));
        int x1 = std::min(w, int(std::max(a.x, b.x) + radius + 1));
        int y0 = std::max(0, int(std::min(a.y, b.y) - radius));
        int y1 = std::min(h, int(std::max(a.y, b.y) + radius + 1));
        float r2 = radius * radius;
        auto d2 = [&](float u, float v) {
            float t = std::clamp((u * dx + v * dy) * inv, 0.f, 1.f);
            float rx = u - dx * t, ry = v - dy * t;
            return rx * rx + ry * ry;
        };
        // Project subpixels onto finite segments, then form a union of
        // sample masks. This never uses the production tangent equations.
        for (int j = y0; j < y1; ++j) {
            for (int i = x0; i < x1; ++i) {
                auto &dst = glyph[j * h + i];
                float u = i - a.x, v = j - a.y;
                float centre = std::sqrt(d2(u + .5f, v + .5f));
                if (centre > radius + .708f) {
                    continue;
                }
                for (int bit = 0; bit < N * N; bit += 64) {
                    auto &word = dst.word[bit / 64];
                    if (word == UINT64_MAX) {
                        continue;
                    }
                    if (centre < radius - .708f) {
                        word = UINT64_MAX;
                        continue;
                    }
                    for (int s = 0; s < 64; s++) {
                        Dot tap = points[bit + s];
                        word |= uint64_t(d2(u + tap.x, v + tap.y) <= r2) << s;
                    }
                }
            }
        }
    }

    void curve(Dot a, Dot c, Dot b) {
        float curvature = std::abs(a.x - 2 * c.x + b.x) + std::abs(a.y - 2 * c.y + b.y);
        int count = 1 + int(std::sqrt(curvature / .004f));
        Dot prev = a;
        for (int i = 1; i <= count; ++i) {
            float t = float(i) / count, s = 1 - t;
            Dot p{s * s * a.x + 2 * s * t * c.x + t * t * b.x,
                  s * s * a.y + 2 * s * t * c.y + t * t * b.y};
            stroke(prev, p);
            prev = p;
        }
    }

    void finish() {
        for (int j = 0; j < h; ++j) {
            for (int i = 0; i < w; ++i) {
                auto &dst = glyph[j * h + i];
                unsigned count = 0;
                for (auto bits : dst.word) {
                    count += std::popcount(bits);
                }
                sheet[(j + y) * Type::pitch + i + x] = (count * 255 + N * N / 2) / (N * N);
                dst = {};
            }
        }
    }
};

template <class T> auto draw(const char *label) {
    auto t = Clock::now();
    T pen;
    pen.sheet.reserve(768 * Type::pitch);
    for (size_t i = Type::sizes.size(); i--;) {
        Face face{Type::sizes[i]};
        paths::typeset(face, pen);
    }
    printf("%s startup %.3f ms\n", label,
           std::chrono::duration<double, std::milli>(Clock::now() - t).count());
    return std::move(pen.sheet);
}

void audit(const char *label, const Type &type, const std::vector<uint8_t> &ref,
           const std::vector<uint8_t> &test) {
    if (ref.size() != test.size()) {
        std::abort();
    }
    for (int cap : {0, 8, 12, 16, 18, 24, 36}) {
        int count = 0, peak = 0, candidate = 0;
        double bias = 0, aa = 0, rms = 0;
        std::vector<uint8_t> absolute;
        auto compare = [&](size_t k) {
            if (!ref[k] && !test[k]) {
                return;
            }
            int d = test[k] - ref[k];
            ++count;
            bias += d;
            aa += ref[k];
            rms += d * d;
            absolute.push_back(std::abs(d));
            if (std::abs(d) > peak) {
                peak = std::abs(d);
                candidate = int(k);
            }
        };
        if (cap) {
            const auto &face = type.atMost(cap);
            for (auto g : face.glyphs) {
                for (int j = 0; j < face.height; j++) {
                    for (int i = 0; i < g.width; i++) {
                        compare((g.y + j) * Type::pitch + g.x + i);
                    }
                }
            }
        } else {
            for (size_t k = 0; k < ref.size(); ++k) {
                compare(k);
            }
        }
        auto p95 = absolute.begin() + count * 95 / 100;
        std::nth_element(absolute.begin(), p95, absolute.end());
        printf(
            "%s cap%2d active %6d  bias %+.3f%%  RMS %.2f/255  p95 %d/255  peak %d/255 at %d,%d\n",
            label, cap, count, bias * 100 / aa, std::sqrt(rms / count), int(*p95), peak,
            candidate % Type::pitch, candidate / Type::pitch);
    }
}

} // namespace

int main() {
    Type type;
    auto t = Clock::now();
    auto glyphs = type.rasterize();
    printf("engine startup %.3f ms\n",
           std::chrono::duration<double, std::milli>(Clock::now() - t).count());
    auto baseline = draw<Baseline>("centre distance");
    auto grid = draw<Samples<16>>("256 taps");
    auto dense = draw<Samples<32>>("1024 taps");
    audit("engine", type, dense, glyphs);
    audit("distance", type, dense, baseline);
    audit("256 taps", type, dense, grid);
}
