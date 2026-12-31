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
    for (int j = -2; j < 2; ++j) {
        for (int i = -2; i < 2; ++i) {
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
            for (int y = 2; y < side - 1; ++y) {
                auto p = first + 2 * y * pitch;
                auto row = nodes.data() + y * stride;
                for (int x = 2; x < side - 1; ++x) {
                    const auto h = p + 2 * x;
                    if (*h <= 2048 + 16 * 12) {
                        continue;
                    }
                    float a = float(h[2] - h[-2]), b = float(h[2 * pitch] - h[-2 * pitch]);
                    // The 40 m secant spans 640 height codes at a 45 degree slope.
                    // Fade from grade .90 to 1.93 before adding any horizontal slip.
                    float k = a * a + b * b;
                    if (k <= 576.f * 576.f) {
                        continue;
                    }
                    float t = std::min(1.f, (std::sqrt(k) - 576.f) * (1.f / 659.2f));
                    int code = int(.5f + 255.f * t * t * (3.f - 2.f * t));
                    if (!code || waterline(h, pitch)) {
                        continue;
                    }
                    if (land && wooded(h, land + 2 * x + 2 * y * gridSide, pitch)) {
                        continue;
                    }
                    row[x] = uint8_t(code);
                }
            }

            // Pages assigned to transport earthworks precede the measured
            // rock pages in the grade table. Pin all nine controls together.
            auto ready = field.grades.payload();
            int key = 4 * ty + tx;
            if (auto start = ready[key]; start) {
                const auto roads = field.grades.transport[key];
                for (int y = 0; y < side / 2; ++y) {
                    for (int x = 0; x < side / 2; ++x) {
                        unsigned word = ready[start + (y * 1024 + x) / 2];
                        unsigned p = (word >> (16 * (x & 1))) & 65535;
                        if (!p || p > roads) {
                            continue;
                        }
                        for (int j = 0; j <= 2; j++) {
                            std::fill_n(nodes.data() + (2 * y + j) * stride + 2 * x, 3, 0);
                        }
                    }
                }
            }
            // Lakes include non-zero water levels, regardless of altitude.
            // Expand their exact raster support before reducing to 20 m.
            if (lakes && !lakes->row.empty()) {
                for (int y = 0; y < gridSide; ++y) {
                    for (auto i = lakes->row[bottom + y]; i < lakes->row[bottom + y + 1]; ++i) {
                        auto run = lakes->spans[i];
                        int l = std::max(0, (int(run.left) - left) / 2 - 2);
                        int r = std::min(side, (int(run.right) - left) / 2 + 2);
                        if (l > r) {
                            continue;
                        }
                        for (int j = std::max(0, y / 2 - 2); j <= std::min(side, y / 2 + 2); ++j) {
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
// The depth resolve never has to guess which normal to use from the
// altitude or slope. Each occupied 160 m block stores its 8x8 quads, one
// little-endian word per bilinear interpolation. An empty 40 km tile
// takes no storage. The same bytes drive the terrain evaluator.
void Exposure::pack(std::vector<uint32_t> &dst, std::array<uint32_t, 16> &offsets) const {
    constexpr int b = 8, pages = side / b;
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
                uint32_t bits = 0, buf[b * b];
                for (int i = 0; i < b; ++i) {
                    auto row = g.data() + x + (y + i) * stride;
                    for (int h = 0; h < b; ++h) {
                        auto p = row + h;
                        uint32_t q = uint32_t(p[0]) | (uint32_t(p[1]) << 8) |
                                     (uint32_t(p[stride]) << 16) | (uint32_t(p[stride + 1]) << 24);
                        bits |= q;
                        buf[i * b + h] = q;
                    }
                }
                if (bits != 0) {
                    dst[start + (y / b) * pages + x / b] = uint32_t(dst.size());
                    dst.insert(dst.end(), buf, buf + b * b);
                }
            }
        }
    }
}
} // namespace fly::joint
