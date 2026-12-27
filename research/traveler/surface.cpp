#include "airfield_survey.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <random>
#include <stdexcept>
#include <vector>
#include <zstd.h>

using namespace fly;
using Clock = std::chrono::steady_clock;

static void check(bool result, const char *detail) {
    if (!result) {
        throw std::runtime_error(detail);
    }
}

int main(int argc, char **argv) try {
    std::ifstream file("assets/kerrville.ground.zst", std::ios::binary | std::ios::ate);
    check(bool(file), "Ground pack missing");
    std::vector<uint8_t> packed(size_t(file.tellg()));
    file.seekg(0);
    file.read(reinterpret_cast<char *>(packed.data()), packed.size());
    std::vector<uint8_t> data(AirfieldSurvey::bytes);
    check(ZSTD_decompress(data.data(), data.size(), packed.data(), packed.size()) == data.size(),
          "Size");
    AirfieldSurvey survey(data);
    auto local = survey.local(), wide = survey.wide();
    auto bounds = survey.nearDomain();
    HeightMesh mesh;
    auto start = Clock::now();
    float epsilon = argc > 1 ? std::stof(argv[1]) : .075f;
    mesh.build(wide, local, 220.f, epsilon);
    double time = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    printf("%zu vertices %zu triangles %.2f MiB %.2f ms build\n", mesh.vertices.size(),
           mesh.indices.size() / 3, (mesh.vertices.size() * 8 + mesh.indices.size() * 4) / 1048576.,
           time);
    std::vector<uint64_t> edges;
    edges.reserve(mesh.indices.size());
    int64_t area = 0;
    for (auto &tile : mesh.patches) {
        for (uint32_t i = tile.first; i < tile.end; i += 3) {
            for (int j = 0; j < 3; ++j) {
                uint32_t u = mesh.indices[i + j], v = mesh.indices[i + (j + 1) % 3];
                auto a = mesh.vertices.at(u), b = mesh.vertices.at(v);
                check(u != v && tile.x <= a.x && a.x <= tile.x + tile.width && tile.y <= a.y &&
                          a.y <= tile.y + tile.width && tile.low <= a.z && a.z <= tile.high,
                      "Patch bounds");
                area += int64_t(b.x) * a.y - int64_t(b.y) * a.x;
                if ((a.x == b.x && (a.x == 0 || a.x == mesh.far.width)) ||
                    (a.y == b.y && (a.y == 0 || a.y == mesh.far.width))) {
                    continue;
                }
                edges.push_back((uint64_t(std::min(u, v)) << 32) | (uint64_t(std::max(u, v)) << 1) |
                                (u > v));
            }
        }
    }
    check(area == 2LL * mesh.far.width * mesh.far.width, "Survey footprint");
    std::sort(edges.begin(), edges.end());
    check(edges.size() % 2 == 0, "Odd boundary count");
    for (size_t i = 0; i < edges.size(); i += 2) {
        check((edges[i] ^ 1) == edges[i + 1] && (i == 0 || edges[i - 1] < edges[i]),
              "Unpaired edge");
    }
    printf("%zu interior edges paired exactly twice\n", edges.size() / 2);

    double maxNear = 0, maxRunway = 0, maxGap = 0, ms = 0;
    auto &g = mesh.near;
    auto grid = [&](int i, int j) {
        double x = mesh.lattice.x + (g.x + i) * mesh.lattice.z;
        double y = mesh.lattice.y + (g.y + j) * mesh.lattice.z;
        auto at = [&](double dx, double dy) {
            double z = mesh.height(x + dx, y + dy);
            check(std::isfinite(z), "Missing contact");
            return z;
        };
        double z = at(0, 0);
        if (i == 0 || j == 0 || i == g.width || j == g.width) {
            for (double d : {-1e-5, 1e-5}) {
                maxGap = std::max({maxGap, std::abs(at(d, 0) - z), std::abs(at(0, d) - z)});
            }
        }
        double t = std::clamp(std::min(std::min(x - bounds.x, bounds.x + bounds.z - x),
                                       std::min(y - bounds.y, bounds.y + bounds.w - y)) /
                                  220.,
                              0., 1.);
        double h = std::lerp(wide.sample(x, y), local.sample(x, y), t * t * (3. - 2. * t));
        double err = std::abs(h - z);
        maxNear = std::max(maxNear, err);
        if (std::abs(x) < 24 && y >= -64 && y <= 1800) {
            maxRunway = std::max(maxRunway, err);
        }
    };
    for (int i = 0; i <= g.width; ++i) {
        grid(i, 0);
        grid(i, g.width);
        grid(0, i);
        grid(g.width, i);
    }
    std::mt19937 gen(731);
    for (int i = 0; i < 50000; ++i) {
        grid(gen() % g.width, gen() % g.width);
    }
    check(maxGap < .0002 && maxNear <= epsilon + .0001, "Mesh tolerance or seam");
    check(!std::isfinite(mesh.height(mesh.lattice.x - 1, 0)), "Missing edge");
    start = Clock::now();
    double total = 0;
    for (int i = 0; i < 100000; ++i) {
        total += mesh.height(std::sin(i * .1) * 1206., std::cos(i * .1) * 1209. + 500.);
    }
    ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    check(std::isfinite(total), "Contact gap");
    printf("Peak sampled residual %.5f m, strip %.5f m, seam ±10 µm difference %.3f µm, contact "
           "%.2f µs/query\n",
           maxNear, maxRunway, maxGap * 1e6, ms / 100.);
    return 0;
} catch (std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
