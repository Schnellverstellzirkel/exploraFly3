#include "lanes_bridge.hpp"
#include "erosion.hpp"
#include "patches.hpp"
#include <algorithm>
#include <cstdio>
#include <chrono>
#include <stdexcept>
using namespace fly;

int main() try {
    Terrain field;
    const char *file = "assets/olden.efh";
    field.load({&file, 1}, 1);
    auto h = lanes::structures(field);
    const auto first = lanes::bridges(field).size();
    size_t vertices = 0, indices = 0, contacts = 0, wrong = 0;
    double low = 1e9, maxDistance = 0.;
    for (size_t i = first; i < h.size(); ++i) {
        auto &m = h[i];
        if (m.vertices.empty() || m.indices.size() % 3 || m.vertices.size() > 65535) {
            throw std::runtime_error("Guard mesh layout");
        }
        vertices += m.vertices.size();
        indices += m.indices.size();
        double deepest = 0, highest = 0;
        for (auto &v : m.vertices) {
            if (!(std::max(std::abs(v.position.x), std::abs(v.position.y)) <= 64. &&
                  std::abs(norm2(v.normal) - 1.) < 1.e-6 && v.occlusion > 0.)) {
                throw std::runtime_error("Guard vertex");
            }
            auto p = m.origin + v.position;
            auto hit = erosion::ground(field, p.x, p.y, {}, double(patchSide) / patchCells);
            double gap = p.z - hit.height;
            if (gap < -.15) {
                contacts++;
            }
            deepest = std::min(deepest, gap);
            highest = std::max(highest, gap);
            low = std::min(low, gap);
            maxDistance = std::max(maxDistance, gap);
        }
        if (deepest > -.13 || highest < .35) {
            throw std::runtime_error("Unsupported barrier");
        }
        for (size_t j = 0; j < m.indices.size(); j += 3) {
            auto &a = m.vertices.at(m.indices[j]);
            auto &b = m.vertices.at(m.indices[j + 1]);
            auto &c = m.vertices.at(m.indices[j + 2]);
            V3 n = cross(b.position - a.position, c.position - a.position);
            if (!(norm2(n) > 1.e-12 && dot(unit(n), a.normal) > .99999 &&
                  dot(a.normal, b.normal) > .99999 && dot(b.normal, c.normal) > .99999)) {
                wrong++;
            }
        }
    }
    auto t = std::chrono::steady_clock::now();
    for (int i = 0; i < 20; i++) {
        if (lanes::structures(field).size() != h.size()) {
            throw std::runtime_error("Guard count drift");
        }
    }
    auto dt =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() /
        20.;
    std::printf("%zu batches,%zu vertices,%zu triangles,%zu bytes GPU, %.4f ms startup, %zu "
                "embedded corners, z %.3f through %.3f, %zu bad faces\n",
                h.size() - first, vertices, indices / 3, vertices * 16 + indices * 2, dt, contacts,
                low, maxDistance, wrong);
    V3 delta{1.7e8, -1.7e8, 0};
    field.origin += delta;
    auto moved = lanes::structures(field);
    for (size_t i = first; i < h.size(); i++) {
        if (length(moved[i].origin - h[i].origin - delta) > 1.e-5 ||
            moved[i].indices != h[i].indices) {
            throw std::runtime_error("Guard origin drift");
        }
        for (size_t j = 0; j < h[i].vertices.size(); j++) {
            if (length(moved[i].vertices.at(j).position - h[i].vertices[j].position) > 1.e-5) {
                throw std::runtime_error("Guard position drift");
            }
        }
    }
    return unsigned(wrong != 0 || contacts < 100);
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
