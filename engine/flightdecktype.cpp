#include "flightdeckpaths.hpp"
#include <stdexcept>

namespace fly::deck {
namespace {
using paths::Dot;

// One horizontal slice of the union of the strokes. At most four separate
// intervals are present in this alphabet, including while a glyph is built.
struct Slice {
    struct Interval {
        float left, right;
    };

    Interval spans[8];
    int count{};
    float y{}, weight{};

    void insert(float left, float right) {
        for (int i = 0; i < count;) {
            auto &a = spans[i];
            if (left > a.right || right < a.left) {
                ++i;
                continue;
            }
            left = std::min(left, a.left);
            right = std::max(right, a.right);
            a = spans[--count];
        }
        if (count == int(std::size(spans))) {
            throw std::logic_error("Too many glyph intersections");
        }
        spans[count++] = {left, right};
    }
};

struct Pen {
    static constexpr int steps = 8, maxHeight = (Type::sizes.back() * 8 + 4) / 5;
    std::vector<uint8_t> &sheet;
    int x{Type::pitch}, y{}, w{}, h{};
    float radius{};
    int first[maxHeight + 1]{};
    Slice slices[maxHeight * steps + 2 * paths::rowCount + 1];

    // Integrate continuously along X. In Y split at every possible flat
    // stroke edge first. A regular sample grid alone changes the weight of
    // all parallel stems together. Every extra boundary adds at most one slice.
    void prepare(const float (&centres)[paths::rowCount]) {
        int n = 0;
        for (int j = 0; j < h; ++j) {
            first[j] = n;
            float bounds[2 * paths::rowCount + 2]{float(j), float(j + 1)};
            int m = 2;
            for (float v : centres) {
                for (float edge : {v - radius, v + radius}) {
                    if (edge > j && edge < j + 1) {
                        bounds[m++] = edge;
                    }
                }
            }
            std::sort(bounds, bounds + m);
            for (int i = 1; i < m; ++i) {
                float height = bounds[i] - bounds[i - 1];
                int divisions = int(std::ceil(steps * height));
                if (!divisions) {
                    continue;
                }
                float weight = height / divisions;
                for (int k = 0; k < divisions; ++k) {
                    auto &s = slices[n++];
                    s.y = bounds[i - 1] + (k + .5f) * weight;
                    s.weight = weight;
                }
            }
        }
        first[h] = n;
        slices[n].y = float(h);
    }

    int lower(float v) const {
        if (v <= 0) {
            return 0;
        }
        if (v >= h) {
            return first[h];
        }
        int i = first[int(v)];
        while (slices[i].y < v) {
            ++i;
        }
        return i;
    }

    void stroke(Dot a, Dot b) {
        if (a.y > b.y) {
            std::swap(a, b);
        }
        int start = lower(a.y - radius), end = lower(b.y + radius);
        float dx = b.x - a.x, dy = b.y - a.y, r2 = radius * radius;
        if (dx == 0 || dy == 0) {
            float left = std::min(a.x, b.x), right = std::max(a.x, b.x);
            for (int k = start; k < end; ++k) {
                auto &s = slices[k];
                float d = std::max(a.y - s.y, s.y - b.y);
                float extent = d <= 0 ? radius : std::sqrt(std::max(0.f, r2 - d * d));
                s.insert(left - extent, right + extent);
            }
            return;
        }
        // The extrema of a swept disk either touch a straight side or
        // one of the circular end caps. Clamp each tangent independently.
        float offset = radius * dx / std::sqrt(dx * dx + dy * dy);
        float inv = 1.f / dy;
        for (int k = start; k < end; ++k) {
            auto &s = slices[k];
            float v = s.y - a.y;
            float lo = std::clamp((v - offset) * inv, 0.f, 1.f);
            float hi = std::clamp((v + offset) * inv, 0.f, 1.f);
            float lv = v - lo * dy, rv = v - hi * dy;
            s.insert(a.x + lo * dx - std::sqrt(std::max(0.f, r2 - lv * lv)),
                     a.x + hi * dx + std::sqrt(std::max(0.f, r2 - rv * rv)));
        }
    }

    void finish() {
        for (int j = 0; j < h; ++j) {
            // Difference array of covered area. A partial endpoint splits
            // the step between adjacent columns. Resolve once per pixel.
            float delta[2 * Type::sizes.back() + 2]{};
            if (w + 2 > int(std::size(delta))) {
                throw std::logic_error("Invalid glyph width");
            }
            for (int k = first[j]; k < first[j + 1]; ++k) {
                auto &s = slices[k];
                for (int n = 0; n < s.count; ++n) {
                    auto [l, r] = s.spans[n];
                    l = std::clamp(l, 0.f, float(w));
                    r = std::clamp(r, 0.f, float(w));
                    int a = int(l), b = int(r);
                    float u = (l - a) * s.weight, v = (r - b) * s.weight;
                    delta[a] += s.weight - u;
                    delta[a + 1] += u;
                    delta[b] -= s.weight - v;
                    delta[b + 1] -= v;
                }
                s.count = 0;
            }
            auto row = sheet.data() + (y + j) * Type::pitch + x;
            float sum = 0;
            for (int i = 0; i < w; ++i) {
                sum += delta[i];
                row[i] = uint8_t(std::clamp(sum * 255.f + .5f, 0.f, 255.f));
            }
        }
    }

    void curve(Dot a, Dot control, Dot b) {
        // For a quadratic the maximum deviation from a chord is bounded
        // by |a-2c+b|/(4n²). Keep the chord error below 0.02 px.
        float x2 = a.x - 2 * control.x + b.x;
        float y2 = a.y - 2 * control.y + b.y;
        int n = 1 + int(std::sqrt((std::abs(x2) + std::abs(y2)) / .08f));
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

} // namespace

Glyph Face::next(std::string_view &text) const {
    int c = uint8_t(text.front());
    text.remove_prefix(1);
    if (c < 32 || c > 126) {
        int d = text.empty() ? 0 : uint8_t(text.front());
        if (c == 0xc2 && (d == 0xa9 || d == 0xb0 || d == 0xb7)) {
            c = d == 0xa9 ? paths::copyrightMark : d == 0xb0 ? paths::degree : paths::middleDot;
        } else {
            c = '?';
        }
        while (!text.empty() && (text.front() & 0xc0) == 0x80) {
            text.remove_prefix(1);
        }
    }
    return glyphs[c - 32];
}

int Face::width(std::string_view text) const {
    int w = 0;
    while (!text.empty()) {
        w += next(text).width;
    }
    return w;
}

std::vector<uint8_t> Type::rasterize() {
    std::vector<uint8_t> sheet;
    sheet.reserve(768 * pitch);
    // Pack tallest first so shorter glyphs can fill a row's unused suffix.
    Pen pen{sheet};
    for (size_t i = sizes.size(); i--;) {
        faces[i].cap = sizes[i];
        paths::typeset(faces[i], pen);
    }
    return sheet;
}

const Face &Type::atMost(int cap) const {
    auto end = std::upper_bound(sizes.begin(), sizes.end(), cap);
    return faces[std::max(0, int(end - sizes.begin()) - 1)];
}
} // namespace fly::deck
