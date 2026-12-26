#include "cockpit_faces.hpp"
#include "../shaders/cockpit_scales.inc"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <charconv>
#include <cmath>
#include <string_view>

namespace fly::wyvern {
namespace {
constexpr float tau = 6.28318530718f;

struct XY {
    float x{}, y{};

    XY operator+(XY b) const { return {x + b.x, y + b.y}; }

    XY operator-(XY b) const { return {x - b.x, y - b.y}; }

    XY operator*(float s) const { return {x * s, y * s}; }
};

XY radial(float turns) {
    return {std::sin(turns * tau), std::cos(turns * tau)};
}

float dot2(XY a, XY b) {
    return a.x * b.x + a.y * b.y;
}

// The round instrument numerals have a different stroke from the hull
// lettering. Rasterize quadratic centre lines into five spare 64² tiles,
// two figures per tile. The same distance is used at both scales.
void numerals(Faces &atlas) {
    constexpr int n = 64;
    std::array<float, n * n> distance;
    auto segment = [&](XY a, XY b) {
        XY d = b - a;
        float inv = 1.f / std::max(dot2(d, d), 1.e-10f);
        auto lo = [](float x) { return std::max(0, int(4 * x + 23)); };
        auto hi = [](float x) { return std::min(n - 1, int(4 * x + 40)); };
        int x0 = lo(std::min(a.x, b.x)), x1 = hi(std::max(a.x, b.x));
        int y0 = lo(std::min(a.y, b.y)), y1 = hi(std::max(a.y, b.y));
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                XY q = XY{.25f * x - 7.875f, .25f * y - 7.875f} - a;
                XY p = q - d * std::clamp(dot2(q, d) * inv, 0.f, 1.f);
                distance[x + n * y] = std::min(distance[x + n * y], dot2(p, p));
            }
        }
    };
    auto line = [&](std::initializer_list<XY> points) {
        // Each interior point is a tangent intersection. Join adjacent
        // spans at the midpoint so the writing instrument never jumps.
        const XY *last = points.end() - 1;
        XY at = *points.begin();
        for (auto p = points.begin() + 1; p < last; ++p) {
            XY end = p + 1 == last ? *last : (*p + *(p + 1)) * .5f;
            XY start = at;
            for (int i = 1; i <= 6; ++i) {
                float f = float(i) / 6.f;
                XY next = start * ((1 - f) * (1 - f)) + *p * (2 * f * (1 - f)) + end * (f * f);
                segment(at, next);
                at = next;
            }
        }
        if (points.size() == 2) {
            segment(at, *last);
        }
    };
    auto ellipse = [&](float x, float y, float a, float b) {
        XY prev{x, y + b};
        for (int j = 1; j <= 36; ++j) {
            XY v = radial(float(j) / 36), next{x + a * v.x, y + b * v.y};
            segment(prev, next);
            prev = next;
        }
    };
    for (int digit = 0; digit < 10; ++digit) {
        distance.fill(4.f);
        switch (digit) {
        case 0:
            ellipse(0, 0, 2.83f, 5.f);
            break;
        case 1:
            line({{0, 5}, {0, -5}});
            break;
        case 2:
            line({{-2.82f, 3.54f},
                  {-1.6f, 5.25f},
                  {1.6f, 5.1f},
                  {3.3f, 3.05f},
                  {2.47f, .88f},
                  {-2.6f, -2.36f},
                  {-2.88f, -4.9f},
                  {-2.62f, -5.f},
                  {2.92f, -5.f}});
            break;
        case 3:
            line({{-2.74f, 5},
                  {2.36f, 5},
                  {2.96f, 4.84f},
                  {-.52f, 1.05f},
                  {-.34f, .78f},
                  {1.8f, .81f},
                  {3.29f, -1.03f},
                  {2.6f, -4.13f},
                  {.43f, -5.24f},
                  {-1.73f, -4.96f},
                  {-2.98f, -3.69f}});
            break;
        case 4:
            line({{1.36f, -5}, {1.36f, 5}});
            line({{1.36f, 5}, {-3.25f, -1.5f}, {-3.15f, -1.67f}, {3.11f, -1.67f}});
            break;
        case 5:
            line({{2.83f, 5},
                  {-1.9f, 5},
                  {-2.29f, 4.83f},
                  {-2.96f, .32f},
                  {-2.66f, .26f},
                  {-.88f, 1.66f},
                  {1.84f, 1.32f},
                  {3.17f, -.37f},
                  {2.8f, -3.73f},
                  {.5f, -5.28f},
                  {-1.53f, -4.77f},
                  {-2.9f, -3.58f}});
            break;
        case 6:
            ellipse(0, -2.2f, 2.77f, 2.8f);
            line({{-2.76f, -1.81f}, {-2.6f, 1.81f}, {.73f, 5}});
            break;
        case 7:
            line({{-2.9f, 5}, {2.78f, 5}, {3.02f, 4.59f}, {-1.64f, -5}});
            break;
        case 8:
            ellipse(0, 2.65f, 2.53f, 2.35f);
            ellipse(0, -2.36f, 2.86f, 2.64f);
            break;
        case 9:
            ellipse(0, 2.2f, 2.77f, 2.8f);
            line({{2.76f, 1.81f}, {2.6f, -1.81f}, {-.73f, -5}});
            break;
        }
        for (int j = 0; j < n * n; ++j) {
            int k = 672 + digit % 5 * n + j % n + (288 + j / n) * Faces::width;
            atlas.atlas[4 * k + 2 + digit / 5] = uint8_t(std::sqrt(distance[j]) * 127.5f + .5f);
        }
    }
}

// The lower BA channels beneath the small charts are unused. Store an
// address table followed by the vector commands for close inspection.
// A 16 × 16 grid per face avoids traversing every stroke at a fragment.
// Each 2 × 2 block is fetched by two gathers. All mips remain ordinary
// coverage elsewhere, with a clear 32-texel guard band at the transition.
struct Strokes {
    struct Entry {
        uint16_t bin;
        uint16_t word[4];
    };

    static constexpr int grid = 16, size = grid * grid, pointers = 416, commands = 424;
    static constexpr int capacity = (Faces::height - commands) * Faces::width / 4;
    static_assert(((undercarriage + 1) * size + 1) <= (commands - pointers) * Faces::width);
    static_assert(capacity < 65536);
    int offset = 0;
    std::array<int, size + 1> counts{};
    std::vector<Entry> list;

    void push(XY centre, XY half, int glyph, int channel, float turns, float length, float width) {
        auto key = [](float x) { return std::clamp(int(8. + x * 8.), 0, 15); };
        // Coordinates in radii, pen and angle share the four high
        // nibbles with ASCII and the ink selection bit.
        auto word = [](float x, int high) {
            return uint16_t((std::clamp(int(x + .5f), 0, 4095)) | ((high & 15) << 12));
        };
        int id = glyph | (channel << 7);
        int weight = std::clamp(int(width * (glyph > 1 ? 128.f : 4096.f) + .5f), 0, 255);
        Entry item{0,
                   {word(2048.f * (1.f + centre.x), id), word(2048.f * (1.f + centre.y), id >> 4),
                    word(4096.f * (turns - std::floor(turns)), weight),
                    word(length * 8192.f, weight >> 4)}};
        for (int y = key(centre.y - half.y - .018f); y <= key(centre.y + half.y + .018f); ++y) {
            for (int x = key(centre.x - half.x - .018f); x <= key(centre.x + half.x + .018f); ++x) {
                int bin = y * grid + x;
                item.bin = uint16_t(bin);
                list.push_back(item);
                ++counts[bin];
            }
        }
    }

    void store(Faces &atlas, int face) {
        if (offset + int(list.size()) > capacity) {
            throw std::length_error("cockpit chart command capacity");
        }
        auto put = [&](int pixel, int word) {
            uint8_t *p = atlas.atlas.data() + 4 * pixel + 2;
            p[0] = uint8_t(word);
            p[1] = uint8_t(word >> 8);
        };
        for (int i = 0; i <= size; ++i) {
            int n = counts[i];
            put(pointers * Faces::width + face * size + i, offset);
            counts[i] = offset;
            offset += n;
        }
        // Match textureGather order (01,11,10,00).
        for (auto &e : list) {
            int j = counts[e.bin]++;
            int k = (commands + 2 * (j / (Faces::width / 2))) * Faces::width +
                    2 * (j % (Faces::width / 2));
            put(k + Faces::width, e.word[0]);
            put(k + Faces::width + 1, e.word[1]);
            put(k + 1, e.word[2]);
            put(k, e.word[3]);
        }
        counts.fill(0);
        list.clear();
    }
};

// The art is authored in gauge radii, with angles in turns clockwise
// from twelve o'clock. Rasterize only the bounds of each printed stroke.
struct Print {
    const Lettering &type;
    uint8_t *pixels;
    int side;
    float scale;
    Strokes *records = nullptr;
    const uint8_t *figures;

    Print(Faces &dst, const Lettering &src, int id)
        : type(src), side(id < 8 ? 256 : 128), scale(side * (116.f / 256.f)) {
        int i = id < 8 ? id : id - 8;
        int offset = (i % (Faces::width / side) + i / (Faces::width / side) * Faces::width) * side;
        figures = dst.atlas.data();
        pixels = dst.atlas.data() + offset * 4 + (id < 8 ? 0 : 2);
    }

    template <class F> void stamp(XY centre, XY radius, int channel, F coverage) {
        XY c = centre * scale + XY{.5f * side - .5f, .5f * side - .5f};
        XY half = radius * scale + XY{1, 1};
        int x0 = std::max(0, int(c.x - half.x)), x1 = std::min(side - 1, int(c.x + half.x));
        int y0 = std::max(0, int(c.y - half.y)), y1 = std::min(side - 1, int(c.y + half.y));
        for (int y = y0; y <= y1; ++y) {
            uint8_t *p = pixels + y * (4 * Faces::width) + channel;
            for (int x = x0; x <= x1; ++x) {
                float a = coverage(XY{x - c.x, y - c.y});
                uint8_t ink = uint8_t(std::clamp(a, 0.f, 1.f) * 255 + .5f);
                p[x * 4] = std::max(p[x * 4], ink);
            }
        }
    }

    void mark(XY a, XY b, float weight, int channel = 0, bool rounded = false) {
        XY centre = (a + b) * .5f, d = (b - a) * .5f;
        float half = std::sqrt(dot2(d, d)), extent = half * scale;
        XY along = d * (1.f / half), across{along.y, -along.x};
        if (records) {
            records->push(centre, {std::abs(d.x) + weight, std::abs(d.y) + weight}, rounded ? 1 : 0,
                          channel, -std::atan2(along.y, along.x) / tau, half, weight);
        }
        float w = weight * scale;
        stamp(centre, {std::abs(d.x) + weight, std::abs(d.y) + weight}, channel, [&](XY p) {
            float x = std::abs(dot2(p, across)), y = std::abs(dot2(p, along));
            if (rounded) {
                float over = std::max(0.f, y - std::max(0.f, extent - .5f * w));
                x = std::sqrt(x * x + over * over);
                return std::min({1.f, w, .5f + .5f * w - x});
            }
            return std::min({1.f, w, .5f + .5f * w - x}) * std::clamp(.5f + extent - y, 0.f, 1.f);
        });
    }

    void tick(float angle, float inner, float outer, float weight, int ch = 0, XY c = {}) {
        XY n = radial(angle);
        mark(c + n * inner, c + n * outer, weight, ch, true);
    }

    void arc(float start, float end, float r, float weight, int ch = 0, XY c = {}) {
        int n = int(std::ceil(std::abs(end - start) * 140));
        XY prev = c + radial(start) * r;
        for (int i = 1; i <= n; ++i) {
            XY next = c + radial(std::lerp(start, end, float(i) / n)) * r;
            XY d = next - prev;
            // Small shared overlap at the joints between chord segments.
            mark(prev - d * .13f, next + d * .13f, weight, ch);
            prev = next;
        }
    }

    void text(std::string_view s, XY c, float height, float pen = .76f, int channel = 0,
              float turn = 0) {
        constexpr float pitch = 8.9f;
        float size = height / (10.f + 2 * pen);
        XY up = radial(turn), right{up.y, -up.x};
        XY origin = c - right * (size * pitch * .5f * (float(s.size()) - 1));
        float dx = .5f / (scale * size), norm = 1.f / (size * scale);
        for (unsigned char ch : s) {
            if (ch > 32 && ch <= 95) {
                int i = int(ch) - 32;
                const auto *tile =
                    type.atlas.data() + ((i & 7) + (i >> 3) * Lettering::width) * Lettering::tile;
                int digit = ch - '0';
                bool numeral = digit >= 0 && digit <= 9;
                int width = numeral ? Faces::width : Lettering::width;
                int channelByte = numeral ? 2 + digit / 5 : 0;
                const uint8_t *plane =
                    numeral
                        ? figures + 4 * (672 + 64 * (digit % 5) + 288 * Faces::width) + channelByte
                        : reinterpret_cast<const uint8_t *>(tile);
                float r = .69f * height;
                if (records) {
                    records->push(origin, {r, r}, ch, channel, turn, size, pen);
                }
                stamp(origin, {r, r}, channel, [&](XY p) {
                    // Evaluate the unsmoothed pen field before integrating
                    // subpixel coverage. Thin counters stay open on small dials.
                    float x = dot2(p, right) * norm, y = dot2(p, up) * norm;
                    if (std::abs(x) > 5.5f || std::abs(y) > 7.5f) {
                        return 0.f;
                    }
                    auto sample = [&](float u, float v) {
                        float fx = std::clamp(31.5f + 4 * u, 0.f, 62.999f),
                              fy = std::clamp(31.5f + 4 * v, 0.f, 62.999f);
                        int ix = int(fx), iy = int(fy);
                        auto a = plane + 4 * (iy * width + ix), b = a + 4 * width;
                        float ax = a[0] + (fx - ix) * (a[4] - a[0]);
                        float bx = b[0] + (fx - ix) * (b[4] - b[0]);
                        float dist = (ax + (fy - iy) * (bx - ax)) * (2.f / 255.f);
                        return std::clamp(.5f + (pen - dist) / dx, 0.f, 1.f);
                    };
                    float h = dx * .5f;
                    return .25f * (sample(x - h, y - h) + sample(x + h, y - h) +
                                   sample(x - h, y + h) + sample(x + h, y + h));
                });
            }
            origin = origin + right * (size * pitch);
        }
    }

    void number(int n, XY c, float height, float pen = .82f, int ch = 0, float turn = 0) {
        char label[8];
        auto out = std::to_chars(label, label + sizeof(label), n);
        text({label, out.ptr}, c, height, pen, ch, turn);
    }

    void scaleRing(int count, int sub, int step, float start = -.385f, float end = .385f,
                   float h = .158f, int from = 0) {
        for (int i = 0; i <= count * sub; ++i) {
            bool major = !(i % sub);
            float a = std::lerp(start, end, float(i) / (count * sub));
            tick(a, major ? .765f : .858f, .939f, major ? .032f : .014f);
            if (major) {
                number(from + step * (i / sub), radial(a) * .628f, h);
            }
        }
    }

    void engine(std::string_view top, std::string_view bottom, int n, int sub, int step) {
        scaleRing(n, sub, step, -.385f, .385f, n > 7 ? .145f : .166f);
        text(top, {0, .282f}, .113f);
        text(bottom, {0, -.33f}, .098f, .73f, 1);
    }

    void draw(Face id) {
        switch (id) {
        case airspeed: {
            // Wyvern Fig 2. The outer scale finishes at 350 knots, with
            // the rest of the same sweep on the inner ring.
            constexpr int speed[] = {6, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60};
            constexpr float degrees[] = {WYVERN_ASI};
            arc(degrees[6] / 360.f, degrees[11] / 360.f, .553f, .022f);
            for (int i = 0; i < 12; ++i) {
                bool inner = i > 6;
                float angle = degrees[i] / 360.f;
                float outer = inner ? .553f : .957f;
                tick(angle, inner ? .467f : .835f, outer, inner ? .031f : .042f);
                number(speed[i], radial(angle) * (inner ? .372f : .697f), inner ? .123f : .137f,
                       1.04f);
                if (i == 11) {
                    break;
                }
                int count = speed[i + 1] - speed[i];
                float r = i >= 6 ? .553f : .957f;
                for (int j = 1; j < count; ++j) {
                    float t = std::lerp(angle, degrees[i + 1] / 360.f, float(j) / count);
                    tick(t, r - (i >= 6 ? .061f : .088f), r, i >= 6 ? .011f : .018f, i >= 6);
                }
            }
            text("KNOTS", {0, -.126f}, .093f, .97f);
            break;
        }
        case horizonBall:
            for (int i = -2; i <= 2; ++i) {
                tick(.5f + i / 12.f, .773f, .908f, i == 0 ? .054f : .041f);
            }
            text("6A/3827", {0, .844f}, .068f, .85f, 1);
            break;
        case variometer:
            for (int i = -8; i <= 8; ++i) {
                bool major = !(i % 2);
                float a = -.25f + i * (float(WYVERN_CLIMB) / 720.f);
                tick(a, major ? .804f : .882f, .939f, major ? .039f : .018f, !major);
                if (i % 4 == 0) {
                    number(std::abs(i / 2), radial(a) * .668f, .218f, 1.09f, i == 8);
                }
            }
            text("UP", {0, .267f}, .147f);
            text("DOWN", {0, -.254f}, .128f, .77f, 1);
            text("1000 FT/MIN", {0, -.445f}, .074f, .65f, 1);
            break;
        case altimeter:
            for (int i = 0; i < 20; ++i) {
                tick(i / 20.f, .822f, .955f, (i & 1) ? .02f : .041f, i % 4 != 0);
                if (!(i & 1)) {
                    number(i / 2, radial(i / 20.f) * .657f, .223f, 1.27f, (i / 2) & 1);
                }
            }
            text("ALT", {-.322f, 0}, .138f, .98f);
            text("100", {-.247f, .723f}, .074f, .69f, 1, -.055f);
            text("FEET", {.243f, .723f}, .074f, .69f, 1, .055f);
            text("1000", {-.163f, .40f}, .065f, .69f, 1, -.068f);
            text("10000", {-.144f, .29f}, .058f, .65f, 1, -.068f);
            text("50000 FT.", {0, -.397f}, .071f, .69f, 1);
            text("1013", {.236f, -.246f}, .092f, .69f);
            break;
        case compassCard:
            for (int i = 0; i < 72; ++i) {
                float a = i / 72.f;
                tick(a,
                     i % 6 == 0 ? .748f
                     : (i & 1)  ? .865f
                                : .817f,
                     .918f, i % 6 == 0 ? .036f : .017f);
                if (!(i % 18)) {
                    text(std::string_view("NESW").substr(i / 18, 1), radial(a) * .61f, .19f, 1.f, 0,
                         a);
                } else if (!(i % 6)) {
                    number(i / 2, radial(a) * .61f, .143f, .82f, 1, a);
                }
            }
            break;
        case turnSlip:
            for (int sign : {-1, 1}) {
                arc(0, sign * 34.f / 360, .690f, .012f, 1);
                arc(.5f, .5f + sign * 46.f / 360, .681f, .012f, 1);
                for (int i = 1; i <= 4; ++i) {
                    float a = .5f + sign * i * (11.5f / 360.f);
                    tick(a, .682f, i % 2 ? .72f : .76f, .014f, 1);
                    if (i % 2 == 0) {
                        number(i, radial(a) * .815f, .105f, .82f, 1, -.5f + a);
                    }
                }
                for (int i : {5, 10, 20}) {
                    float a = sign * (i == 20 ? 34.f : i * 2.f) / 360;
                    tick(a, .693f, .742f, .012f, 1);
                    number(i, radial(a) * .826f, .093f, .77f, 1, a);
                }
                text(sign < 0 ? "L" : "R", {.566f * sign, 0}, .157f, .86f);
                text("SIDE", {sign * .357f, .449f}, .074f, .7f, 1);
                text("SLIP", {sign * .357f, .359f}, .074f, .7f, 1);
                text("TURN", {sign * .445f, -.351f}, .081f, .7f, 1);
            }
            break;
        case engineSpeed:
            engine("R.P.M.", "X 100", 10, 5, 10);
            break;
        case radioHeight: {
            constexpr float marks[] = {WYVERN_RADIO};
            // Each channel carries a complete scale. A mechanical range
            // shutter in the original obscures one row of figures.
            for (int range : {0, 1}) {
                for (int i = 0; i < 9; ++i) {
                    float angle = marks[i] / 360.f;
                    tick(angle, .786f, .935f, .023f, range);
                    if (!(i & 1)) {
                        number(range ? 5 * i : i / 2, radial(angle) * .626f, .168f, .827f, range);
                    }
                    if (i == 8) {
                        break;
                    }
                    for (int j = 1; j < 5; ++j) {
                        tick(std::lerp(angle, marks[i + 1] / 360.f, j * .2f), .835f, .931f, .012f,
                             range);
                    }
                }
                text("HUNDRED FEET", {0, .313f}, .074f, .72f, range);
                text("RADIO", {0, -.209f}, .105f, .76f, range);
                text("ALTITUDE", {0, -.339f}, .099f, .76f, range);
            }
            break;
        }
        case torque:
            engine("TORQUE", "LB/SQ IN", 8, 5, 50);
            break;
        case fuelPressure:
            engine("FUEL", "LB/SQ IN", 8, 4, 100);
            break;
        case jetTemperature:
            engine("JET PIPE", "C X 100", 10, 5, 1);
            break;
        case oilPressure:
            engine("OIL", "LB/SQ IN", 5, 4, 20);
            break;
        case oilTemperature: {
            XY c{0, -.64f};
            constexpr float marks[] = {WYVERN_OIL};
            arc(marks[0] / 360.f, marks[3] / 360.f, 1.135f, .017f, 0, c);
            for (int i = 0; i <= 12; ++i) {
                int j = std::min(i / 4, 2);
                float a = std::lerp(marks[j], marks[j + 1], .25f * (i - j * 4)) / 360.f;
                tick(a, i % 2 ? 1.061f : 1.021f, 1.134f, i % 2 ? .014f : .023f, i % 2, c);
                if (i % 4 == 0) {
                    number(i * 10, c + radial(a) * .872f, .146f, .85f);
                }
            }
            text("OIL", {0, -.038f}, .155f);
            text("C", {-.625f, -.35f}, .118f, .83f, 1);
            break;
        }
        case pneumatic:
            for (int i = 0; i <= 20; ++i) {
                float a = i / 40.f - .25f;
                tick(a, i % 4 ? .866f : .765f, .934f, i % 4 ? .017f : .037f);
                if (!(i % 4)) {
                    number(i / 4, radial(a) * .634f, .145f);
                }
            }
            text("AIR", {0, .316f}, .118f);
            text("X100", {0, .168f}, .088f);
            text("BRAKES", {0, -.478f}, .083f, .71f, 1);
            for (int k : {-1, 1}) {
                XY c{k * .37f, -.25f};
                arc(.25f, .75f, .368f, .019f, 0, c);
                for (int i = 0; i < 7; ++i) {
                    tick(.25f + i / 12.f, .296f, .376f, .026f, 0, c);
                }
                text(k < 0 ? "L" : "R", {k * .37f, -.754f}, .143f);
            }
            break;
        case clockFace:
            for (int i = 0; i < 60; ++i) {
                float a = i / 60.f;
                tick(a, i % 5 ? .868f : .763f, .937f, i % 5 ? .015f : .032f);
                if (!(i % 5)) {
                    number(i ? i / 5 : 12, radial(a) * .635f, .162f, .91f);
                }
            }
            text("SMITHS", {0, .326f}, .069f, .65f, 1);
            break;
        case fuelBody:
            engine("FUEL", "GAL", 6, 5, 50);
            break;
        case fuelInner:
            engine("FUEL", "GAL", 6, 5, 10);
            break;
        case fuelOuter:
            engine("FUEL", "GAL", 5, 4, 40);
            break;
        case flapPosition:
            tick(-.25f, .685f, .916f, .034f);
            tick(-.13f, .685f, .916f, .034f);
            tick(.01f, .685f, .916f, .034f);
            tick(.25f, .685f, .916f, .034f);
            arc(-.25f, .25f, .91f, .02f);
            text("UP", {-.482f, 0}, .135f);
            text("TAKE OFF", {0, .395f}, .119f);
            text("DOWN", {.475f, 0}, .104f);
            text("FLAPS", {0, -.378f}, .145f, .92f, 1);
            break;
        case trimPosition:
            arc(-.20f, .20f, .864f, .02f);
            arc(.30f, .70f, .864f, .02f);
            for (int i = -5; i <= 5; i++) {
                tick(i * .04f, .764f, .866f, .027f);
                tick(.5f + i * .04f, .764f, .866f, .027f);
            }
            text("AILERON", {0, .37f}, .114f);
            text("RUDDER", {0, -.37f}, .114f);
            break;
        case airTemperature:
            scaleRing(5, 4, 20, -.385f, .385f, .144f, -60);
            text("AIR", {0, .271f}, .152f);
            text("DEG C", {0, -.35f}, .104f);
            break;
        case oxygen:
            engine("OXYGEN", "LB/SQ IN", 6, 4, 300);
            break;
        case contactHeight:
            engine("ALT", "1000 FT", 10, 5, 1);
            break;
        case loadMeter:
            scaleRing(6, 4, 2, -.385f, .385f, .164f, -4);
            text("G", {0, .3f}, .174f);
            break;
        case volts:
            engine("VOLTS", "D.C.", 6, 5, 5);
            break;
        case standby:
            break;
        case mach: {
            constexpr float d[] = {WYVERN_MACH};
            for (int i = 0; i < 6; ++i) {
                float a = d[i] / 360.f;
                tick(a, .80f, .93f, .033f);
                number(i + 5, radial(a) * .65f, .181f, .98f);
                if (i == 5) {
                    break;
                }
                for (int j = 1; j < 5; ++j) {
                    tick(std::lerp(a, d[i + 1] / 360.f, j * .2f), .865f, .93f, .018f);
                }
            }
            arc(-.02f, .11f, .946f, .032f);
            text("MACH", {0, .248f}, .149f);
            break;
        }
        case undercarriage: {
            std::string_view title = "UNDERCARRIAGE";
            for (int i = 0; i < int(title.size()); ++i) {
                float angle = (i - 6) * .012f;
                text(title.substr(i, 1), radial(angle) * .864f, .092f, .69f, 0, angle);
            }
            text("UNLOCKED", {0, .51f}, .083f);
            text("LOCKED DOWN", {0, -.478f}, .081f);
            text("PULL TO CHANGE LAMPS", {0, -.287f}, .062f);
            text("P", {-.61f, .291f}, .126f);
            text("S", {.61f, .291f}, .126f);
            text("T", {0, -.855f}, .117f);
            text("NIGHT", {-.191f, .213f}, .072f, .73f, 0, -.141f);
            text("DAY", {.223f, .188f}, .072f, .73f, 0, .141f);
            break;
        }
        case airPosition:
            for (int i = 0; i < 72; ++i) {
                float a = i / 72.f;
                tick(a, .80f, .95f, i % 6 ? .017f : .05f);
                if (!(i % 6)) {
                    number(i / 2, radial(a) * .624f, .13f, .72f, 0, a);
                }
            }
            text("A.P.I.", {0, -.296f}, .116f);
            break;
        }
    }
};
} // namespace

Faces::Faces(const Lettering &type) {
    size_t bytes = 0;
    for (int i = 0; i < levels; ++i) {
        bytes += (width >> i) * (height >> i) * 4;
    }
    atlas.resize(bytes);
    numerals(*this);
    Strokes commands;
    for (int id = airspeed; id <= undercarriage; ++id) {
        Print print(*this, type, id);
        print.records = &commands;
        print.draw(Face(id));
        commands.store(*this, id);
    }
    size_t offset = 0;
    for (int i = 1; i < levels; ++i) {
        int w = width >> i, h = height >> i;
        size_t next = offset + size_t(16 * w) * h;
        for (int y = 0; y < h; ++y) {
            const uint8_t *a = atlas.data() + offset + y * (16 * w), *b = a + 8 * w;
            uint8_t *dst = atlas.data() + next + y * (4 * w);
            for (int x = 0; x < w; ++x) {
                for (int k = 0; k < 4; ++k) {
                    int j = 8 * x + k;
                    dst[x * 4 + k] = uint8_t((a[j] + a[j + 4] + b[j] + b[j + 4] + 2) / 4);
                }
            }
        }
        offset = next;
    }
}
} // namespace fly::wyvern
