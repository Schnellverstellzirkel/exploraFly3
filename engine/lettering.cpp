#include "lettering.hpp"
#include <algorithm>
#include <cmath>

namespace fly::wyvern {
namespace {
struct Pt {
    float x, y;
};

using Path = std::initializer_list<Pt>;

struct Segment {
    float x, y, dx, dy, inv;

    Segment(Pt a, Pt b)
        : x(a.x), y(a.y), dx(b.x - x), dy(b.y - y), inv(1.f / (dx * dx + dy * dy)) {}

    float distance2(float u, float v) const {
        float t = std::clamp(((u - x) * dx + (v - y) * dy) * inv, 0.f, 1.f);
        float ax = u - x - t * dx, ay = v - y - t * dy;
        return ax * ax + ay * ay;
    }
};

uint8_t sample(float v) {
    return uint8_t(std::clamp(v, 0.f, 1.f) * 255.f + .5f);
}

// Area contribution of a directed edge, integrated exactly over the
// pixel. The edge has been clipped vertically. Integrate clamp(x,0,1)
// over its remaining horizontal extent using its piecewise primitive.
float meanX(float a, float b) {
    if (std::min(a, b) >= 1.f) {
        return 1.f;
    }
    if (std::max(a, b) <= 0.f) {
        return 0.f;
    }
    if (std::abs(a - b) < .0001f) {
        return std::clamp(.5f * (a + b), 0.f, 1.f);
    }
    auto area = [](float x) { return x >= 1.f ? x - .5f : x <= 0.f ? 0.f : .5f * x * x; };
    return (area(b) - area(a)) / (b - a);
}

void stencil(Lettering &sheet, int slot, std::initializer_list<Path> paths) {
    constexpr int tile = Lettering::tile, width = Lettering::width;
    constexpr int cells = tile * tile;
    float areas[cells]{}, distance[cells];
    bool inside[cells]{};
    std::fill_n(distance, cells, 1.f);
    for (auto path : paths) {
        Pt previous = path.end()[-1];
        for (auto next : path) {
            Segment s(previous, next);
            previous = next;
            // Bound the distance work to a one-unit band around each edge.
            int x0 = std::max(0, int(std::floor(4 * (std::min(s.x, next.x) + 4))));
            int x1 = std::min(tile, int(std::ceil(4 * (std::max(s.x, next.x) + 6))));
            int y0 = std::max(0, int(std::floor(4 * (std::min(s.y, next.y) + 2))));
            int y1 = std::min(tile, int(std::ceil(4 * (std::max(s.y, next.y) + 4))));
            for (int y = y0; y < y1; ++y) {
                float v = (y + .5f) * .25f - 3.f;
                for (int x = x0; x < x1; ++x) {
                    float u = (x + .5f) * .25f - 5.f;
                    auto &d = distance[y * tile + x];
                    d = std::min(d, s.distance2(u, v));
                }
                float lo = std::max(v - .125f, std::min(s.y, next.y));
                float hi = std::min(v + .125f, std::max(s.y, next.y));
                if (hi <= lo) {
                    continue;
                }
                float slope = s.dx / s.dy;
                auto at = [&](float t) { return 4.f * (s.x + 5.f + (t - s.y) * slope); };
                float a = at(lo), b = at(hi);
                float dv = std::copysign((hi - lo) * 4.f, s.dy);
                int end = std::min(tile, int(std::ceil(std::max(a, b))));
                for (int x = 0; x < end; x++) {
                    areas[y * tile + x] += dv * meanX(a - x, b - x);
                }
                if ((s.y > v) != (next.y > v)) {
                    int bound = std::min(tile, int(std::ceil(at(v) - .5f)));
                    for (int x = 0; x < bound; x++) {
                        inside[y * tile + x] ^= true;
                    }
                }
            }
        }
    }
    int start = (slot - 32) % 8 * tile + (slot - 32) / 8 * tile * width;
    for (int i = 0; i < cells; ++i) {
        float signedDistance = (inside[i] ? -1.f : 1.f) * std::sqrt(distance[i]);
        uint8_t ink = sample(std::abs(areas[i]));
        sheet.atlas[start + i % tile + i / tile * width] = {sample(.5f + .5f * signedDistance), ink,
                                                            ink, ink};
    }
}
} // namespace

Lettering::Lettering() {
    static_assert(sizeof(Ink) == 4);
    int count = 0;
    for (int i = 0; i < levels; i++) {
        count += (width >> i) * (width >> i);
    }
    atlas.resize(count, {255, 0, 0, 0});
    std::vector<Segment> edges;
    edges.reserve(24);
    auto draw = [&](char c, std::initializer_list<Path> paths) {
        int base = (c - 32) % 8 * tile + (c - 32) / 8 * tile * width;
        edges.clear();
        for (auto path : paths) {
            for (auto i = path.begin() + 1; i != path.end(); ++i) {
                edges.emplace_back(i[-1], i[0]);
            }
        }
        for (int y = 0; y < tile; y++) {
            for (int x = 0; x < tile; x++) {
                float u = (x + .5f - tile * .5f) * .25f + 3.f;
                float v = (y + .5f - tile * .5f) * .25f + 5.f;
                float d = 4.f;
                for (auto &edge : edges) {
                    d = std::min(d, edge.distance2(u, v));
                }
                d = std::sqrt(d);
                auto ink = [&](float radius) { return sample((radius - d) * 4.f + .5f); };
                atlas[base + x + y * width] = {sample(.5f * d), ink(.46f), ink(.70f), ink(.94f)};
            }
        }
    };
    // Hand-drawn narrow block capitals and instrument figures. Stroke
    // centres span 6 by 10 units. The tile margin is for filter support.
    draw('0', {{{0, 1.8},
                {1.4, 0},
                {4.6, 0},
                {6, 1.8},
                {6, 8.2},
                {4.6, 10},
                {1.4, 10},
                {0, 8.2},
                {0, 1.8}}});
    draw('1', {{{.7, 8.2}, {3.3, 10}, {3.3, 0}}, {{1, 0}, {5.6, 0}}});
    draw('2', {{{0, 8.2}, {0, 9}, {1, 10}, {5, 10}, {6, 9}, {6, 7.2}, {0, 1}, {0, 0}, {6, 0}}});
    draw('3', {{{0, 8.9}, {1.2, 10}, {4.7, 10}, {6, 8.7}, {6, 6.3}, {4.7, 5}, {2.5, 5}},
               {{4.7, 5}, {6, 3.8}, {6, 1.4}, {4.6, 0}, {1.3, 0}, {0, 1.3}}});
    draw('4', {{{4.6, 0}, {4.6, 10}, {0, 3.4}, {0, 2.7}, {6.2, 2.7}}});
    draw('5', {{{6, 10},
                {.5, 10},
                {0, 5.3},
                {4.7, 5.3},
                {6, 4},
                {6, 1.4},
                {4.6, 0},
                {1.4, 0},
                {0, 1.4}}});
    draw('6', {{{5.6, 9.3},
                {4.5, 10},
                {2, 10},
                {0, 7.5},
                {0, 1.6},
                {1.6, 0},
                {4.5, 0},
                {6, 1.6},
                {6, 4.2},
                {4.7, 5.5},
                {1.5, 5.5},
                {0, 4}}});
    draw('7', {{{0, 10}, {6, 10}, {6, 9.1}, {.8, 0}}});
    draw('8', {{{1.3, 5},
                {0, 6.3},
                {0, 8.7},
                {1.3, 10},
                {4.7, 10},
                {6, 8.7},
                {6, 6.3},
                {4.7, 5},
                {1.3, 5},
                {0, 3.7},
                {0, 1.3},
                {1.3, 0},
                {4.7, 0},
                {6, 1.3},
                {6, 3.7},
                {4.7, 5}}});
    draw('9', {{{.5, .9},
                {1.7, 0},
                {4, 0},
                {6, 2.5},
                {6, 8.4},
                {4.4, 10},
                {1.5, 10},
                {0, 8.4},
                {0, 5.8},
                {1.3, 4.5},
                {4.5, 4.5},
                {6, 6}}});
    draw('A', {{{0, 0}, {2.8, 10}, {3.2, 10}, {6, 0}}, {{.95, 3.3}, {5.05, 3.3}}});
    draw('B', {{{0, 0}, {0, 10}, {4.4, 10}, {5.8, 8.6}, {5.8, 6.6}, {4.4, 5.2}, {0, 5.2}},
               {{4.4, 5.2}, {6, 3.7}, {6, 1.5}, {4.5, 0}, {0, 0}}});
    draw('C', {{{6, 8.2}, {4.4, 10}, {1.7, 10}, {0, 8.3}, {0, 1.7}, {1.7, 0}, {4.4, 0}, {6, 1.8}}});
    draw('D', {{{0, 0}, {0, 10}, {4, 10}, {6, 8}, {6, 2}, {4, 0}, {0, 0}}});
    draw('E', {{{6, 10}, {0, 10}, {0, 0}, {6, 0}}, {{0, 5.1}, {4.6, 5.1}}});
    draw('F', {{{6, 10}, {0, 10}, {0, 0}}, {{0, 5.1}, {4.6, 5.1}}});
    draw('G', {{{6, 8.3},
                {4.3, 10},
                {1.7, 10},
                {0, 8.3},
                {0, 1.7},
                {1.7, 0},
                {4.3, 0},
                {6, 1.7},
                {6, 4.5},
                {3.5, 4.5}}});
    draw('H', {{{0, 0}, {0, 10}}, {{6, 0}, {6, 10}}, {{0, 5}, {6, 5}}});
    draw('I', {{{3, 0}, {3, 10}}, {{.8, 10}, {5.2, 10}}, {{.8, 0}, {5.2, 0}}});
    draw('J', {{{0, 2.1}, {1.7, 0}, {4.3, 0}, {6, 1.7}, {6, 10}}});
    draw('K', {{{0, 0}, {0, 10}}, {{0, 4.3}, {6, 10}}, {{2.4, 6.5}, {6, 0}}});
    draw('L', {{{0, 10}, {0, 0}, {6, 0}}});
    draw('M', {{{0, 0}, {0, 10}, {3, 4}, {6, 10}, {6, 0}}});
    draw('N', {{{0, 0}, {0, 10}, {6, 0}, {6, 10}}});
    draw('O', {{{0, 1.7},
                {1.7, 0},
                {4.3, 0},
                {6, 1.7},
                {6, 8.3},
                {4.3, 10},
                {1.7, 10},
                {0, 8.3},
                {0, 1.7}}});
    draw('P', {{{0, 0}, {0, 10}, {4.6, 10}, {6, 8.6}, {6, 6}, {4.6, 4.6}, {0, 4.6}}});
    draw('Q', {{{0, 1.7},
                {1.7, 0},
                {4.3, 0},
                {6, 1.7},
                {6, 8.3},
                {4.3, 10},
                {1.7, 10},
                {0, 8.3},
                {0, 1.7}},
               {{3.4, 3.3}, {6.3, -.4}}});
    draw('R', {{{0, 0}, {0, 10}, {4.6, 10}, {6, 8.6}, {6, 6}, {4.6, 4.6}, {0, 4.6}},
               {{3.2, 4.6}, {6, 0}}});
    draw('S', {{{6, 8.6},
                {4.6, 10},
                {1.4, 10},
                {0, 8.6},
                {0, 6.4},
                {1.4, 5},
                {4.6, 5},
                {6, 3.6},
                {6, 1.4},
                {4.6, 0},
                {1.4, 0},
                {0, 1.4}}});
    draw('T', {{{0, 10}, {6, 10}}, {{3, 10}, {3, 0}}});
    draw('U', {{{0, 10}, {0, 1.8}, {1.8, 0}, {4.2, 0}, {6, 1.8}, {6, 10}}});
    draw('V', {{{0, 10}, {2.9, 0}, {3.1, 0}, {6, 10}}});
    draw('W', {{{0, 10}, {.9, 0}, {3, 5.3}, {5.1, 0}, {6, 10}}});
    draw('X', {{{0, 0}, {6, 10}}, {{0, 10}, {6, 0}}});
    draw('Y', {{{0, 10}, {3, 5}, {6, 10}}, {{3, 5}, {3, 0}}});
    draw('Z', {{{0, 10}, {6, 10}, {0, 0}, {6, 0}}});
    draw('+', {{{0, 5}, {6, 5}}, {{3, 2}, {3, 8}}});
    draw('-', {{{0, 5}, {6, 5}}});
    draw('.', {{{3, 0}, {3, .35}}});
    draw('/', {{{0, 0}, {6, 10}}});
    draw('%', {{{0, 0}, {6, 10}},
               {{.4, 8}, {1.2, 7}, {2, 8}, {2, 9}, {1.2, 10}, {.4, 9}, {.4, 8}},
               {{4, 1}, {4.8, 0}, {5.6, 1}, {5.6, 2}, {4.8, 3}, {4, 2}, {4, 1}}});
    // Royal Navy aircraft lettering is square-ended, with clipped
    // corners. The early 813 NAS numeral 2 has a horizontal crossbar.
    // The following artwork uses a ten-unit height and a six-unit width.
    stencil(*this, 35,
            {{{0, 7.86},    {0, 8.94},    {1.06, 10},   {4.94, 10},   {6, 8.94},    {6, 5.55},
              {4.94, 4.49}, {1.69, 4.49}, {1.16, 3.96}, {1.16, 1.15}, {6, 1.15},    {6, 0},
              {0, 0},       {0, 4.43},    {1.2, 5.63},  {4.28, 5.63}, {4.84, 6.19}, {4.84, 8.33},
              {4.32, 8.85}, {1.68, 8.85}, {1.16, 8.33}, {1.16, 7.86}}}); // 2
    stencil(*this, 36,
            {{{0, 10}, {6, 10}, {6, 8.88}, {1.35, 0}, {0, 0}, {4.69, 8.85}, {0, 8.85}}}); // 7
    stencil(*this, 38,
            {{{0, 0},
              {0, 10},
              {4.85, 10},
              {6, 8.85},
              {6, 5.7},
              {4.77, 4.47},
              {3.85, 4.47},
              {6.17, 0},
              {4.82, 0},
              {2.54, 4.47},
              {1.24, 4.47},
              {1.24, 0}},
             {{1.24, 5.62},
              {4.24, 5.62},
              {4.76, 6.14},
              {4.76, 8.31},
              {4.22, 8.85},
              {1.24, 8.85}}}); // R
    stencil(
        *this, 59,
        {{{0, 1.21}, {0, 8.79}, {1.21, 10}, {4.79, 10}, {6, 8.79}, {6, 1.21}, {4.79, 0}, {1.21, 0}},
         {{1.24, 1.77},
          {1.86, 1.15},
          {4.14, 1.15},
          {4.76, 1.77},
          {4.76, 8.23},
          {4.14, 8.85},
          {1.86, 8.85},
          {1.24, 8.23}}}); // O
    stencil(*this, 60,
            {{{-.3, 10},
              {1.02, 10},
              {3, 5.57},
              {4.98, 10},
              {6.3, 10},
              {3.62, 4.2},
              {3.62, 0},
              {2.38, 0},
              {2.38, 4.2}}}); // Y
    stencil(*this, 61,
            {{{-.27, 0},
              {2.22, 10},
              {3.78, 10},
              {6.27, 0},
              {4.99, 0},
              {4.36, 2.7},
              {1.64, 2.7},
              {1.01, 0}},
             {{1.91, 3.86}, {4.09, 3.86}, {3, 8.68}}}); // A
    stencil(*this, 62,
            {{{.24, 0}, {.24, 10}, {1.48, 10}, {1.48, 1.15}, {5.97, 1.15}, {5.97, 0}}}); // L
    stencil(*this, 63,
            {{{0, 0},
              {0, 10},
              {1.42, 10},
              {4.83, 2.77},
              {4.83, 10},
              {6, 10},
              {6, 0},
              {4.58, 0},
              {1.17, 7.23},
              {1.17, 0}}}); // N
    stencil(
        *this, 64,
        {{{-.22, 10}, {1.06, 10}, {3, 1.66}, {4.94, 10}, {6.22, 10}, {3.77, 0}, {2.23, 0}}}); // V
    stencil(*this, 91,
            {{{0, 10},
              {6, 10},
              {6, 8.85},
              {1.32, 1.15},
              {6, 1.15},
              {6, 0},
              {0, 0},
              {0, 1.15},
              {4.68, 8.85},
              {0, 8.85}}}); // Z
    stencil(*this, 92,
            {{{0, 2.58},
              {0, 3.73},
              {3.56, 10},
              {4.99, 10},
              {4.99, 3.73},
              {6.1, 3.73},
              {6.1, 2.58},
              {4.99, 2.58},
              {4.99, 0},
              {3.81, 0},
              {3.81, 2.58}},
             {{1.32, 3.73}, {3.81, 3.73}, {3.81, 8.14}}}); // 4
    stencil(*this, 93,
            {{{0, 1.04},
              {0, 2.13},
              {1.18, 2.13},
              {1.18, 1.7},
              {1.73, 1.15},
              {4.20, 1.15},
              {4.82, 1.77},
              {4.82, 4.7},
              {4.25, 4.13},
              {1.08, 4.13},
              {0, 5.21},
              {0, 8.9},
              {1.10, 10},
              {4.9, 10},
              {6, 8.9},
              {6, 1.1},
              {4.9, 0},
              {1.04, 0}},
             {{1.18, 5.86},
              {1.76, 5.28},
              {4.24, 5.28},
              {4.82, 5.86},
              {4.82, 8.27},
              {4.24, 8.85},
              {1.76, 8.85},
              {1.18, 8.27}}}); // 9
    // Downsample coverage, never threshold the minified distance.
    int first = 0;
    for (int lod = 1; lod < levels; lod++) {
        int next = width >> lod, prev = 2 * next;
        int offset = first + prev * prev;
        for (int y = 0; y < next; y++) {
            for (int x = 0; x < next; x++) {
                auto p = &atlas[first + 2 * (y * prev + x)];
                auto avg = [&](auto field) {
                    return uint8_t(
                        (p[0].*field + p[1].*field + p[prev].*field + p[prev + 1].*field + 2) / 4);
                };
                atlas[offset + y * next + x] = {avg(&Ink::distance), avg(&Ink::light),
                                                avg(&Ink::normal), avg(&Ink::heavy)};
            }
        }
        first = offset;
    }
}
} // namespace fly::wyvern
