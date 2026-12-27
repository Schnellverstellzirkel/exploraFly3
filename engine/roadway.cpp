#include "roadway.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace fly {
double RoadSpan::elevation(double px, double py, double below) const {
    double s = (px - x) * u + (py - y) * v;
    double t = (px - x) * v - (py - y) * u;
    return std::abs(s) <= halfLength && std::abs(t) <= halfWidth
               ? std::max(below, z + s * grade + t * crossfall)
               : below;
}

RoadNetwork::RoadNetwork(std::span<const uint8_t> data, F4 domain) : area(domain) {
    struct Header {
        char magic[8];
        uint32_t routes, decks;
    };

    static_assert(sizeof(Header) == 16 && sizeof(RoadSpan) == 36 && sizeof(RoadPoint) == 12);
    auto take = [&]<class T>(T &record) {
        if (data.size() < sizeof(T)) {
            throw std::runtime_error("Truncated road pack");
        }
        std::memcpy(&record, data.data(), sizeof(T));
        data = data.subspan(sizeof(T));
    };
    Header h;
    take(h);
    if (std::memcmp(h.magic, "EFROAD01", 8) || h.routes > 2048 || h.decks > 256 ||
        !(area.z >= 256 && area.w >= 256 && std::isfinite(area.x + area.y + area.z + area.w))) {
        throw std::runtime_error("Invalid road pack");
    }
    auto inside = [&](float x, float y) {
        return x >= area.x && x <= area.x + area.z && y >= area.y && y <= area.y + area.w;
    };
    decks.resize(h.decks);
    for (auto &d : decks) {
        take(d);
        if (!(inside(d.x, d.y) && std::abs(d.u * d.u + d.v * d.v - 1) < .00001f &&
              std::abs(d.z) <= 1024 && d.halfLength > 0 && d.halfLength <= 160 && d.halfWidth > 0 &&
              d.halfWidth <= 32 && std::abs(d.grade) <= .2f && std::abs(d.crossfall) <= .2f)) {
            throw std::runtime_error("Invalid suspended roadway");
        }
    }
    lines.resize(h.routes);
    for (auto &line : lines) {
        uint32_t n;
        take(n);
        take(line.type);
        if (n < 2 || n > 8192 || n > data.size() / sizeof(RoadPoint) ||
            (line.type != 1200 && line.type != 1400 && line.type != 1740)) {
            throw std::runtime_error("Invalid road");
        }
        line.nodes.resize(n);
        for (uint32_t i = 0; i < n; ++i) {
            auto &b = line.nodes[i];
            take(b);
            if (!(inside(b.x, b.y) && b.radius >= 1 && b.radius <= 16)) {
                throw std::runtime_error("Bad road node");
            }
            if (i == 0) {
                continue;
            }
            auto &a = line.nodes[i - 1];
            float length = std::hypot(b.x - a.x, b.y - a.y);
            if (!(length >= .1f && length <= 12 && std::abs(b.radius - a.radius) < .5f * length)) {
                throw std::runtime_error("Degenerate road interval");
            }
        }
    }
    if (!data.empty()) {
        throw std::runtime_error("Trailing road data");
    }
}

std::vector<F4> RoadNetwork::contacts() const {
    std::vector<F4> edges;
    for (auto &d : decks) {
        for (float s : {-d.halfLength, d.halfLength}) {
            float x = d.x + s * d.u, y = d.y + s * d.v;
            float tx = d.halfWidth * d.v, ty = -d.halfWidth * d.u;
            edges.push_back({x - tx, y - ty, x + tx, y + ty});
        }
    }
    return edges;
}

std::vector<uint32_t> RoadNetwork::grid() const {
    struct Extent {
        int x0, y0, x1, y1;
        uint32_t ref;
    };

    constexpr uint32_t spanFlag = 1u << 31;
    std::vector<Extent> extents;
    std::vector<uint32_t> profile;
    auto bounds = [&](float x0, float y0, float x1, float y1, uint32_t ref) {
        auto x = [&](float v) {
            return std::clamp(int((v - area.x) * (side / area.z)), 0, side - 1);
        };
        auto y = [&](float v) {
            return std::clamp(int((v - area.y) * (side / area.w)), 0, side - 1);
        };
        extents.push_back({x(x0), y(y0), x(x1), y(y1), ref});
    };
    for (auto &d : decks) {
        float rx = std::abs(d.u) * d.halfLength + std::abs(d.v) * d.halfWidth + reach;
        float ry = std::abs(d.v) * d.halfLength + std::abs(d.u) * d.halfWidth + reach;
        bounds(d.x - rx, d.y - ry, d.x + rx, d.y + ry, spanFlag | uint32_t(profile.size()));
        auto words = std::bit_cast<std::array<uint32_t, 9>>(d);
        profile.insert(profile.end(), words.begin(), words.end());
    }
    uint32_t id = 0;
    for (auto &line : lines) {
        const auto &p = line.nodes;
        double station = 0;
        uint32_t kind = line.type == 1200 ? 2u : line.type == 1400 ? 1u : 0u;
        uint32_t tag = (++id << 2) | kind;
        for (size_t i = 1; i < p.size(); ++i) {
            auto a = p[i - 1], b = p[i];
            float dx = b.x - a.x, dy = b.y - a.y;
            float ds = std::hypot(dx, dy);
            float margin = std::max(a.radius, b.radius) + reach;
            bounds(std::min(a.x, b.x) - margin, std::min(a.y, b.y) - margin,
                   std::max(a.x, b.x) + margin, std::max(a.y, b.y) + margin, profile.size());
            // Unit tangent, station, and linearly varying radius. The
            // swept-disc envelope has a closed form offset in roadway.glsl.
            float m = (b.radius - a.radius) / ds;
            for (float q : {a.x, a.y, dx / ds, dy / ds, ds, float(station), a.radius, m,
                            m / std::sqrt(1 - m * m)}) {
                profile.push_back(std::bit_cast<uint32_t>(q));
            }
            profile.push_back(tag);
            station += ds;
        }
    }
    auto each = [&](auto put) {
        for (auto e : extents) {
            for (int y = e.y0; y <= e.y1; ++y) {
                for (int x = e.x0; x <= e.x1; ++x) {
                    put(y * side + x, e.ref);
                }
            }
        }
    };
    constexpr uint32_t cells = side * side;
    std::vector<uint32_t> cursor(cells), out(cells);
    each([&](int i, uint32_t) {
        if (++cursor[i] > 128) {
            throw std::runtime_error("Road grid too dense");
        }
    });
    uint32_t base = cells;
    for (uint32_t i = 0; i < cells; ++i) {
        uint32_t n = cursor[i];
        if (n) {
            out[i] = (base << 8) | n;
        }
        cursor[i] = base;
        base += n;
    }
    out.resize(base);
    each([&](int i, uint32_t ref) { out[cursor[i]++] = base + ref; });
    out.insert(out.end(), profile.begin(), profile.end());
    return out;
}
} // namespace fly
