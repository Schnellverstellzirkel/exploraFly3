#pragma once
#include "detect.hpp"
#include "lanes.hpp"
#include "villages_data.hpp"
#include <fstream>
#include <numbers>

// Reuse the game's quantized footprints. See research/villages and
// research/lanes for attribution of the Kartverket and NVDB inputs.
namespace treetops {
class Clearances {
    struct Building {
        float x, y, c, s, halfLength, halfWidth;
    };

    std::array<std::vector<Building>, 32 * 32> blocks;
    std::vector<uint32_t> lanes;

    static float sq(float x) { return x * x; }

    // This is the distance test in shaders/lanes.glsl. Positions are
    // measured in metres from the island's southwest sample.
    bool onRoad(float x, float y) const {
        using namespace fly::lanes;
        int u = int(x) / 32, v = int(y) / 32;
        unsigned page = lanes[(rootSide + v / 4) * rootSide + u / 4];
        int slot = 4 * (v & 3) + (u & 3);
        if (!(page & (65536u << slot))) {
            return false;
        }
        unsigned head = lanes[roots + 16 * (page & 65535u) + slot];
        float px = x - 32 * u + 16, py = y - 32 * v + 16;
        for (unsigned i = 0; i < (head & 255); ++i) {
            unsigned index = 2 * ((head >> 8) + i);
            unsigned a = lanes[index], b = lanes[index + 1];
            unsigned kind = (a >> 30) | ((b >> 29) & 4);
            if (kind >= 6) {
                continue;
            }
            float ax = (a & 2047) / 32.f, ay = ((a >> 11) & 2047) / 32.f;
            float dx = (b & 2047) / 32.f - ax, dy = ((b >> 11) & 2047) / 32.f - ay;
            float rx = px - ax, ry = py - ay;
            float t =
                std::clamp((dx * rx + dy * ry) / std::max(dx * dx + dy * dy, .0001f), 0.f, 1.f);
            // Keep the trunk off lanes but allow branches to overhang them.
            float gap = (kind == 0 || kind == 3) ? .2f : .5f;
            float width = ((a >> 22) & 255) * .025f;
            if (sq(rx - t * dx) + sq(ry - t * dy) < sq(width + gap)) {
                return true;
            }
        }
        return false;
    }

  public:
    int roofs{}, roads{};

    Clearances() : lanes(fly::lanes::read("assets/lanes.efl")) {
        using namespace fly::village;
        std::ifstream houses("assets/olden.efb", std::ios::binary);
        Header header;
        if (!houses.read(reinterpret_cast<char *>(&header), sizeof header) ||
            header.magic != Header{}.magic || !header.count ||
            header.region != unsigned(fly::Region::olden)) {
            throw std::runtime_error("Can't read Olden village footprints");
        }
        for (unsigned i = 0; i < header.count; i++) {
            Roof r;
            if (!houses.read(reinterpret_cast<char *>(&r), sizeof r) || !r.valid()) {
                throw std::runtime_error("Invalid Olden footprint");
            }
            float angle = r.turn * (std::numbers::pi_v<float> / 32768);
            Building b{r.east / 64.f - west, r.north / 64.f - south, std::cos(angle),
                       std::sin(angle),      r.length / 8.f,         r.width / 8.f};
            float sx = std::abs(b.c) * b.halfLength + std::abs(b.s) * b.halfWidth + 9;
            float sy = std::abs(b.s) * b.halfLength + std::abs(b.c) * b.halfWidth + 9;
            for (int y = std::max(0, int((b.y - sy) / 128));
                 y <= std::min(31, int(std::floor((b.y + sy) / 128))); y++) {
                for (int x = std::max(0, int((b.x - sx) / 128));
                     x <= std::min(31, int(std::floor((b.x + sx) / 128))); x++) {
                    blocks[x + y * 32].push_back(b);
                }
            }
        }
    }

    bool erase(Crown c) {
        float x = (c.x + .5f) / 16, y = (c.y + .5f) / 16;
        for (auto &b : blocks[(c.x >> 11) + 32 * (c.y >> 11)]) {
            float dx = x - b.x, dy = y - b.y;
            float u = std::max(0.f, std::abs(dx * b.c + dy * b.s) - b.halfLength);
            float v = std::max(0.f, std::abs(dy * b.c - dx * b.s) - b.halfWidth);
            if (u * u + v * v < sq(c.radius / 32.f + .25f)) {
                ++roofs;
                return true;
            }
        }
        if (onRoad(20480 + west + x, 20480 + south + y)) {
            ++roads;
            return true;
        }
        return false;
    }
};
} // namespace treetops
