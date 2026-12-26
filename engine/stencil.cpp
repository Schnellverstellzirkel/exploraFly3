#include "stencil.hpp"
#include <algorithm>
#include <cmath>
#include <string_view>

namespace fly::wyvern {
namespace {
using Ink = Stencil::Ink;
using Channel = uint8_t Ink::*;
constexpr int width = Stencil::width;
constexpr float root = .866025403784439f;

uint8_t coverage(float d) {
    return uint8_t(255.f * std::clamp(.5f - d, 0.f, 1.f) + .5f);
}

// Bake entire inscriptions so a distant sample can integrate several
// characters at once. The existing typeface provides distances in units
// of the pen, with four samples per unit and an unpainted outer margin.
struct Painter {
    Ink *dst;
    const Lettering::Ink *font;

    void text(Channel channel, std::string_view word, float x, float y, float height,
              float pen = .77f, float c = 1.f, float s = 0.f) const {
        const float scale = height / (10.f + 2 * pen);
        const float step = 4.f / scale;
        const float pitch = 9.25f * scale;
        const float size = .5f * pitch * (float(word.size()) - 1.f);
        // Walk only the small rotated glyph bounds. The coordinates in
        // this atlas increase upwards, as on the aircraft.
        const float rx = scale * (4.4f * std::abs(c) + 6.4f * std::abs(s)) + 1.f;
        const float ry = scale * (4.4f * std::abs(s) + 6.4f * std::abs(c)) + 1.f;
        for (size_t n = 0; n < word.size(); ++n) {
            const int code = word[n] - 32;
            if (code <= 0 || code >= 64) {
                continue;
            }
            const auto *tile = font + (code % 8 + (code / 8) * Lettering::width) * Lettering::tile;
            const float dx = float(n) * pitch - size;
            const float cx = x + c * dx - .5f, cy = y + s * dx - .5f;
            for (int j = std::max(0, int(cy - ry)); j <= std::min(width - 1, int(cy + ry)); ++j) {
                for (int i = std::max(0, int(cx - rx)); i <= std::min(width - 1, int(cx + rx));
                     ++i) {
                    float u = 31.5f + ((i - cx) * c + (j - cy) * s) * step;
                    float v = 31.5f + ((j - cy) * c - (i - cx) * s) * step;
                    if (u < 0.f || v < 0.f || u >= 63.f || v >= 63.f) {
                        continue;
                    }
                    auto *p = tile + int(u) + Lettering::width * int(v);
                    auto row = [&](int k) {
                        float a = p[k].distance, b = p[k + 1].distance;
                        return a + (b - a) * (u - int(u));
                    };
                    const float a = row(0), b = row(Lettering::width);
                    const float d = (a + (b - a) * (v - int(v))) * (2.f / 255.f);
                    auto &dstInk = dst[i + j * width].*channel;
                    dstInk = std::max(dstInk, coverage(scale * (d - pen)));
                }
            }
        }
    }

    void warning() const {
        // A.M.O. A189/49. Nine-inch equilateral triangle with its apex
        // down. The surrounding DANGER inscriptions face the three edges.
        constexpr float radius = 9.f * .0254f * width / (.320f * 4.f * root);
        constexpr float cx = width * .5f, cy = cx + .5f * radius;
        constexpr float offset = radius + 17.f;
        for (float s : {-root, root}) {
            text(&Ink::red, "DANGER", cx - offset * s, cy - offset * .5f, 24.f, .97f, -.5f, s);
        }
        text(&Ink::red, "DANGER", cx, cy + offset, 24.f, .97f);
        text(&Ink::white, "EJECTION", cx, cy + 61.f, 40.f, .98f);
        text(&Ink::white, "SEAT", cx, cy + 12.f, 43.f, .98f);
        for (int j = int(cy - 2 * radius - 1); j <= int(cy + radius + 1); ++j) {
            float y = (j + .5f) - cy;
            float span = (radius + .5f * y + 1.f) / root;
            for (int i = int(cx - span); i <= int(cx + span); ++i) {
                float x = (i + .5f) - cx;
                float d = std::max(y, std::abs(x) * root - .5f * y) - radius;
                auto &p = dst[j * width + i];
                p.red = std::max<int>(p.red, coverage(d) - p.white);
            }
        }
    }

    void legends() const {
        // 512 x 128 rows, each with a one-texel guard at mip five.
        // The layout is shared with shaders/stencil.glsl.
        text(&Ink::blue, "HOOD EMERGENCY", 256, 80, 27);
        text(&Ink::blue, "RELEASE", 256, 48, 27);
        text(&Ink::blue, "HOOD EMERGENCY", 256, 208, 25);
        text(&Ink::blue, "RELEASE OTHER SIDE", 256, 176, 25);
        text(&Ink::blue, "PINS MUST ALIGN", 256, 336, 25);
        text(&Ink::blue, "FOR WITHDRAWAL", 256, 304, 25);
        text(&Ink::blue, "TRESTLE HERE", 128, 448, 19);
        text(&Ink::blue, "WALKWAY INBOARD", 384, 448, 15);

        text(&Ink::alpha, "OPEN", 189, 64, 37, .82f);
        for (int j = 36; j < 92; ++j) {
            for (int i = 255; i < 390; ++i) {
                float v = std::abs(j + .5f - 64.f);
                float bar = std::max(std::abs(i + .5f - 313.f) - 48.f, v - 6.f);
                float tip = std::max(345.f - (i + .5f), (i + .5f - 385.f) * .5f + v * root);
                dst[j * width + i].alpha = coverage(std::min(bar, tip));
            }
        }
        text(&Ink::alpha, "WALKWAY FORWARD", 128, 192, 15);
        text(&Ink::alpha, "FUEL 95 GALS", 384, 192, 19);
        text(&Ink::alpha, "OIL", 128, 336, 26);
        text(&Ink::alpha, "9 GALS", 128, 304, 26);
        text(&Ink::alpha, "OXYGEN", 384, 320, 32);
        text(&Ink::alpha, "272", 128, 448, 60, .94f);
        text(&Ink::alpha, "FIRE", 384, 464, 27);
        text(&Ink::alpha, "HERE", 384, 432, 27);
    }
};
} // namespace

Stencil::Stencil(const Lettering &type) {
    static_assert(sizeof(Ink) == 4 && Lettering::tile == 64);
    int total = 0;
    for (int i = 0; i < levels; ++i) {
        total += (width >> i) * (width >> i);
    }
    atlas.resize(total);
    Painter paint{atlas.data(), type.atlas.data()};
    paint.warning();
    paint.legends();
    // Disjoint red and white coverage, never an sRGB or distance average.
    // Ties to even keep the quantization bias small on the finest strokes.
    auto *src = atlas.data();
    for (int lod = 1; lod < levels; ++lod) {
        int n = width >> lod, prev = 2 * n;
        auto *dst = src + prev * prev;
        for (int y = 0; y < n; ++y) {
            for (int x = 0; x < n; ++x) {
                auto *p = src + 2 * (y * prev + x);
                auto avg = [&](Channel c) {
                    int sum = p[0].*c + p[1].*c + p[prev].*c + p[prev + 1].*c;
                    return uint8_t((sum + 1 + ((sum >> 2) & 1)) >> 2);
                };
                uint8_t r = avg(&Ink::red), w = avg(&Ink::white);
                dst[y * n + x] = {r, std::min(w, uint8_t(255 - r)), avg(&Ink::blue),
                                  avg(&Ink::alpha)};
            }
        }
        src = dst;
    }
}
} // namespace fly::wyvern
