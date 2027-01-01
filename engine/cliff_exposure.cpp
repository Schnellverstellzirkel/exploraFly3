#include "cliff_exposure.hpp"
#include "contact.lakes.hpp"
#include "survey.hpp"

namespace fly::joint {
namespace {
// The generated shore and its depth queries share an unchanged bed.
bool waterline(const uint16_t *p, int pitch) {
    for (int j = -2; j <= 2; ++j) {
        auto q = p + j * pitch;
        if (std::min({q[-2], q[-1], q[0], q[1], q[2]}) <= 2048 + 16 * 12) {
            return true;
        }
    }
    return false;
}

// Reserve the full support of nearby rooted cover. In particular do not
// pull a wall sideways under a flat, tree-bearing shelf or scree apron.
bool wooded(const uint16_t *p, const uint16_t *cover, int pitch) {
    for (int j = -1; j < 1; ++j) {
        for (int i = -1; i < 1; ++i) {
            auto sample = cover[gridSide * j + i];
            if (!(sample >> 12) || (sample & 240) < 112) {
                continue;
            }
            auto q = p + pitch * j + i;
            int a = q[0], b = q[1], c = q[pitch], d = q[pitch + 1];
            if (a + b + c + d >= 4 * (2048 + 16000)) {
                continue;
            }
            // Keep the conservative version of the crown placement test.
            float dx = float(b + d - a - c), dy = float(c + d - a - b);
            if (dx * dx + dy * dy <= 560.f * 560.f) {
                return true;
            }
        }
    }
    return false;
}
} // namespace

bool Exposure::build(const Terrain &field, const Survey *cover, const ContactLakes *lakes) {
    bool any = false;
    for (int ty = 0; ty < field.height / gridSide; ++ty) {
        for (int tx = 0; tx < field.width / gridSide; ++tx) {
            auto region = field.regions.at(tx, ty);
            if (region != Region::fjord && region != Region::olden) {
                continue;
            }
            const auto pitch = field.width;
            auto &nodes = grid[ty * 4 + tx];
            nodes.assign(stride * stride, 0);
            const auto land = cover && !cover->cells[unsigned(region)].empty()
                                  ? cover->cells[unsigned(region)].data()
                                  : nullptr;
            const int left = tx * gridSide, bottom = ty * gridSide;
            const auto first = field.values.data() + bottom * pitch + left;
            for (int y = 2; y < side - 2; ++y) {
                auto p = first + y * pitch;
                auto row = nodes.data() + y * stride;
                for (int x = 2; x < side - 2; ++x) {
                    const auto h = p + x;
                    if (*h <= 2048 + 16 * 12) {
                        continue;
                    }
                    float a = float(h[1] - h[-1]), b = float(h[pitch] - h[-pitch]);
                    // The 20 m secant spans 320 height codes at a 45 degree slope.
                    // Fade from grade .90 to 1.93 before adding any horizontal slip.
                    float k = a * a + b * b;
                    if (k <= 288.f * 288.f) {
                        continue;
                    }
                    float t = std::min(1.f, (std::sqrt(k) - 288.f) * (1.f / 329.6f));
                    int code = int(.5f + 255.f * t * t * (3.f - 2.f * t));
                    if (!code || waterline(h, pitch)) {
                        continue;
                    }
                    if (land && wooded(h, land + x + y * gridSide, pitch)) {
                        continue;
                    }
                    row[x] = uint8_t(code);
                }
            }

            // The photographed and planted trees have explicit root
            // positions independent of the statistical nursery. Pin the
            // four supports of each rooted 10 m cell, even on steep land.
            if (cover) {
                auto pin = [&](int e, int n) {
                    if (unsigned(e) >= gridSide * 160u || unsigned(n) >= gridSide * 160u) {
                        return;
                    }
                    auto p = nodes.data() + (n / 160) * stride + e / 160;
                    p[0] = p[1] = p[stride] = p[stride + 1] = 0;
                };
                if (region == Region::olden) {
                    for (auto c : cover->observed) {
                        pin((20480 + 2800) * 16 + c.x, (20480 + 1000) * 16 + c.y);
                    }
                }
                for (auto plant : cover->planted) {
                    if (plant.key / Survey::pages != unsigned(region)) {
                        continue;
                    }
                    unsigned page = plant.key % Survey::pages;
                    pin(128 * 16 * (page % 320) + plant.tree.x,
                        128 * 16 * (page / 320) + plant.tree.y);
                }
            }
            // Pages assigned to transport earthworks precede the measured
            // rock pages in the grade table. Pin all 25 controls together.
            auto ready = field.grades.payload();
            int key = 4 * ty + tx;
            constexpr int patchCount = side / 4;
            static_assert(patchCount * patchCount / 2 == Grades::directory);
            if (auto start = ready[key]; start) {
                const auto roads = field.grades.transport[key];
                for (int y = 0; y < patchCount; ++y) {
                    for (int x = 0; x < patchCount; ++x) {
                        unsigned word = ready[start + (y * patchCount + x) / 2];
                        unsigned p = (word >> (16 * (x & 1))) & 65535;
                        if (!p || p > roads) {
                            continue;
                        }
                        for (int j = 0; j <= 4; j++) {
                            std::fill_n(nodes.data() + (4 * y + j) * stride + 4 * x, 5, 0);
                        }
                    }
                }
            }
            // Lakes include non-zero water levels, regardless of altitude.
            // Expand their exact raster support by the protected 20 m margin.
            if (lakes && !lakes->row.empty()) {
                for (int y = 0; y < gridSide; ++y) {
                    for (auto i = lakes->row[bottom + y]; i < lakes->row[bottom + y + 1]; ++i) {
                        auto run = lakes->spans[i];
                        int l = std::max(0, int(run.left) - left - 2);
                        int r = std::min(side, int(run.right) - left + 2);
                        if (l > r) {
                            continue;
                        }
                        for (int j = std::max(0, y - 2); j <= std::min(side, y + 2); ++j) {
                            std::fill_n(nodes.data() + j * stride + l, r - l + 1, 0);
                        }
                    }
                }
            }
            any = true;
        }
    }
    return any;
}
// Store 17x17 vertices per active 160 m block. A row is six
// overlapping words of four bytes. Two aligned loads give each quad,
// including the last interval of a block. No per-frame weight copies.
void Exposure::pack(std::vector<uint32_t> &dst, std::array<uint32_t, 16> &offsets) const {
    constexpr int b = 16, pages = side / b;
    for (size_t j = 0; j < grid.size(); ++j) {
        const auto &g = grid[j];
        if (g.empty()) {
            continue;
        }
        auto start = uint32_t(dst.size());
        offsets[j] = start;
        dst.resize(start + pages * pages);
        for (int y = 0; y < side; y += b) {
            for (int x = 0; x < side; x += b) {
                uint32_t buf[6 * (b + 1)], bits = 0;
                for (int i = 0; i <= b; ++i) {
                    auto row = g.data() + x + (y + i) * stride;
                    for (int h = 0; h < 6; ++h) {
                        auto p = row + 3 * h;
                        uint32_t q = uint32_t(p[0]) | (uint32_t(p[1]) << 8);
                        if (h < 5) {
                            q |= (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
                        }
                        bits |= q;
                        buf[i * 6 + h] = q;
                    }
                }
                if (bits) {
                    dst[start + (y / b) * pages + x / b] = uint32_t(dst.size());
                    dst.insert(dst.end(), std::begin(buf), std::end(buf));
                }
            }
        }
    }
}
} // namespace fly::joint
