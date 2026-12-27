#include "airfield_survey.hpp"
#include "read_pack.hpp"
#include "roadway.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>

using namespace fly;

namespace {
void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

using V = HeightMesh::Vertex;

double area(V a, V b, V c) {
    return double(b.x - a.x) * (c.y - a.y) - double(b.y - a.y) * (c.x - a.x);
}

// Check signed area, winding, paired interior edges and the exact boundary
// on every alternate, including cut cells next to the outer survey.
using Edge = std::pair<uint32_t, uint32_t>;

std::vector<Edge> boundary(const HeightMesh &m, std::span<const uint32_t> indices, unsigned width) {
    std::vector<uint64_t> all;
    all.reserve(indices.size());
    double sum = 0;
    for (size_t i = 0; i < indices.size(); i += 3) {
        double a =
            area(m.vertices[indices[i]], m.vertices[indices[i + 1]], m.vertices[indices[i + 2]]);
        require(a < 0, "Winding");
        sum -= a;
        for (int j = 0; j < 3; ++j) {
            uint32_t x = indices[i + j], y = indices[i + (j + 1) % 3];
            all.push_back(uint64_t(std::min(x, y)) << 32 | uint64_t(std::max(x, y)) << 1 | (x > y));
        }
    }
    require(sum == 2. * width * width, "Footprint");
    std::sort(all.begin(), all.end());
    std::vector<Edge> out;
    for (size_t i = 0; i < all.size(); ++i) {
        if (i + 1 < all.size() && (all[i] ^ 1) == all[i + 1]) {
            ++i;
            continue;
        }
        out.emplace_back(uint32_t(all[i] >> 32), uint32_t(all[i]));
    }
    return out;
}

// Evaluate all actual full-detail vertices against the selected coarser
// triangle planes. The two triangulations are nested, so extrema of their
// difference occur at these vertices.
void verify(const HeightMesh &m, std::span<const uint32_t> idx) {
    for (auto i : idx) {
        require(i < m.vertices.size(), "Invalid vertex");
    }
    size_t levels = 0;
    std::vector<double> fraction;
    for (const auto &patch : m.patches) {
        std::vector<Edge> outline;
        constexpr int row = 65;
        std::array<double, row * row> elevation;
        int step = patch.width / 64;
        for (auto r : patch.alternate) {
            if (!r.end) {
                continue;
            }
            ++levels;
            if (outline.empty()) {
                outline =
                    boundary(m, idx.subspan(patch.first, patch.end - patch.first), patch.width);
            }
            require(r.end <= idx.size() && r.first < r.end && r.end % 3 == 0 && r.first % 3 == 0,
                    "Bad range");
            require(outline == boundary(m, idx.subspan(r.first, r.end - r.first), patch.width),
                    "Edge mismatch");
            elevation.fill(INFINITY);
            auto slot = [&](V v) {
                return size_t((v.y - patch.y) / step * row + (v.x - patch.x) / step);
            };
            for (uint32_t k = r.first; k < r.end; k += 3) {
                V a = m.vertices[idx[k]], b = m.vertices[idx[k + 1]], c = m.vertices[idx[k + 2]];
                double d = area(a, b, c);
                int y1 = std::max({a.y, b.y, c.y}), x1 = std::max({a.x, b.x, c.x});
                for (int y = std::min({a.y, b.y, c.y}); y <= y1; y += step) {
                    for (int x = std::min({a.x, b.x, c.x}); x <= x1; x += step) {
                        V v{uint16_t(x), uint16_t(y), 0};
                        double u = area(b, c, v), w = area(c, a, v), t = d - u - w;
                        if (u <= 0 && w <= 0 && t <= 0) {
                            elevation.at(slot(v)) = (u * a.z + w * b.z + t * c.z) / d;
                        }
                    }
                }
            }
            double loss = 0;
            for (uint32_t i = patch.first; i < patch.end; ++i) {
                V v = m.vertices[idx[i]];
                loss = std::max(loss, std::abs(v.z - elevation.at(slot(v))));
            }
            if (!(loss <= r.metres + .00005)) {
                std::fprintf(stderr, "Measured %.8f claimed %.8f on page %u,%u\n", loss, r.metres,
                             patch.x, patch.y);
                throw std::runtime_error("Height bound violated");
            }
            fraction.push_back(loss / std::max(.00005f, r.metres));
        }
    }
    require(levels > 0, "No progressive pages");
    std::sort(fraction.begin(), fraction.end());
    printf("%zu independent alternatives, observed/claimed loss p10 %.3f p50 %.3f p90 %.3f\n",
           levels, fraction[fraction.size() / 10], fraction[fraction.size() / 2],
           fraction[9 * fraction.size() / 10]);
}
} // namespace

int main() try {
    auto data = readPack("assets/kerrville.ground.zst", AirfieldSurvey::bytes, true);
    AirfieldSurvey survey(data);
    RoadNetwork road(readPack("assets/kerrville.roads.zst", 1u << 20), survey.coverDomain());
    HeightMesh mesh;
    std::vector<uint32_t> render;
    auto start = std::chrono::steady_clock::now();
    mesh.build(survey.wide(), survey.local(), 220.f, .075f, road.contacts(), &render);
    printf(
        "%.1f ms build, %zu indices, %zu extra bytes\n",
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(),
        mesh.indices.size(), (render.size() - mesh.indices.size()) * 4);
    require(std::equal(mesh.indices.begin(), mesh.indices.end(), render.begin()), "Base mismatch");
    verify(mesh, render);
    auto packed = mesh.pack(render);
    size_t bytes = mesh.indexOffset() + packed.indices.size() * 2 + packed.vertices.size() * 8;
    printf("%zu bytes packed, %zu vertices, %zu bytes saved\n", bytes, packed.vertices.size(),
           render.size() * 4 + mesh.vertices.size() * 8 - bytes);
    auto check = [&](uint32_t first, uint32_t n, uint32_t base) {
        for (uint32_t i = first; i < first + n; ++i) {
            auto a = mesh.vertices.at(render[i]),
                 b = packed.vertices.at(base + packed.indices.at(i));
            require(a.x == b.x && a.y == b.y && a.z == b.z, "Address changed a vertex");
        }
    };
    mesh.fullResolution(check);
    for (size_t i = 0; i < mesh.patches.size(); ++i) {
        auto &patch = mesh.patches[i];
        auto entry = packed.directory[i];
        require(entry.start == mesh.indexOffset() / 2 + patch.first &&
                    entry.base == patch.vertexBase,
                "Page key");
        for (auto &r : patch.alternate) {
            check(r.first, r.end - r.first, entry.base);
        }
    }
    std::array<std::array<float, 16>, 930> path;
    std::ifstream track("assets/kerrville.track", std::ios::binary);
    require(bool(track.read(reinterpret_cast<char *>(&path), sizeof(path))), "Camera input");
    for (double zoom : {1., 6., .5}) {
        for (double budget : {0., .20, .32, .50}) {
            size_t tris = 0, draws = 0;
            auto st = std::chrono::steady_clock::now();
            for (auto &key : path) {
                Camera c{{key[0], key[1], key[2]},
                         orientation(key[3], key[4], key[5]),
                         2 * std::atan(540. / 1575.) / zoom,
                         .025};
                mesh.visible(
                    c, 16. / 9,
                    [&](uint32_t first, uint32_t n, uint32_t) {
                        require(first + n <= render.size(), "Draw bounds");
                        ++draws;
                        tris += n / 3;
                    },
                    budget ? 1080 : 0, budget);
            }
            printf("%.1fx %.2fpx %.2f us %.1f draws %zu faces\n", zoom, budget,
                   std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - st)
                           .count() /
                       930,
                   draws / 930., tris / 930);
        }
    }
    return 0;
} catch (std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
