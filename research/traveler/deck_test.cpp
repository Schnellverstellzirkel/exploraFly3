#include "approach_track.hpp"
#include "traveler.hpp"
#include <cstdio>
#include <stdexcept>

using namespace fly;

namespace {
#include "../../shaders/traveler.inc"

V3 actuate(const traveler::Vertex &v, F4 aim) {
    V3 p = v.point.xyz();
    if (v.point.w < Powder || v.normal.w == 0) {
        return p;
    }
    auto d = traveler::datum();
    auto shaft = unit(-d.forward + .115 * d.up);
    if (v.normal.w == 2) {
        return p - .064 * aim.z * shaft;
    }
    if (v.point.w == WingSkin) {
        double side = std::copysign(1., v.coordinates.x), command = side * aim.x;
        V3 arm = d.world({0., v.coordinates.z, v.coordinates.w});
        V3 hinge = unit(d.right + side * std::tan(rad(5.)) * d.up);
        double a = v.normal.w == 3 ? rad(30.) * aim.w : rad(command > 0 ? -15. : -7.5) * command;
        return p + (std::cos(a) - 1.) * arm + std::sin(a) * cross(hinge, arm) +
               hinge * dot(hinge, arm) * (1. - std::cos(a));
    }
    V3 pivot = v.coordinates.xyz(), arm = p - pivot;
    double a = -aim.x * 1.28;
    return pivot + arm * std::cos(a) + cross(shaft, arm) * std::sin(a) +
           shaft * (dot(shaft, arm) * (1. - std::cos(a)) + .074 * aim.y);
}

bool covered(const traveler::Geometry &m, V3 eye, V3 ray) {
    auto point = [&](size_t i) { return m.vertices[m.indices[i]].point.xyz(); };
    for (size_t i = 0; i < m.indices.size(); i += 3) {
        V3 a = point(i), b = point(i + 1), c = point(i + 2);
        V3 n = cross(b - a, c - a);
        double d = dot(n, ray);
        if (std::abs(d) < 1.e-12) {
            continue;
        }
        double t = dot(n, a - eye) / d;
        if (!(t > 0. && t < 2.)) {
            continue;
        }
        V3 h = eye + ray * t;
        if (dot(n, cross(b - a, h - a)) >= 0. && dot(n, cross(c - b, h - b)) >= 0. &&
            dot(n, cross(a - c, h - c)) >= 0.) {
            return true;
        }
    }
    return false;
}

unsigned reject(const Lens &l, V3 p) {
    double y = dot(p, l.forward.xyz());
    double x = dot(p, l.right.xyz()) / l.right.w - l.offset.x * y;
    double z = -dot(p, l.up.xyz()) / l.up.w - l.offset.y * y;
    return unsigned(y < l.forward.w) | unsigned(x < -y) << 1 | unsigned(x > y) << 2 |
           unsigned(z < -y) << 3 | unsigned(z > y) << 4;
}
} // namespace

int main() try {
    auto m = traveler::interior();
    auto basis = traveler::datum();
    auto check = [&](const char *name, int across, int tall, auto target) {
        unsigned probes = 0, holes = 0;
        for (V3 eye : {V3{}, V3{.095, .08, -.105}, V3{-.09, .12, -.071}}) {
            for (int j = 0; j < tall; ++j) {
                for (int i = 0; i < across; ++i) {
                    probes++;
                    if (!covered(m, eye, basis.world(target(i, j)) - eye)) {
                        holes++;
                    }
                }
            }
        }
        std::printf("%u / %u unobstructed rays through %s\n", holes, probes, name);
        if (holes != 0) {
            throw std::runtime_error("Gap in cabin");
        }
    };
    check("lower cabin", 43, 17,
          [](int i, int j) { return V3{-.308 + i * .027, .77, -.510 - j * .035}; });
    check("roof", 29, 11,
          [](int i, int j) { return V3{-.220 + i * .034, .065 + j * .051, .325}; });
    size_t index = 0;
    for (auto &b : m.batches) {
        if (b.first != index || b.count % 3 || index + b.count > m.indices.size()) {
            throw std::runtime_error("Invalid cabin range");
        }
        for (unsigned i = b.first; i < b.first + b.count; ++i) {
            auto &v = m.vertices.at(m.indices[i]);
            for (F4 aim : {F4{}, F4{-1, 1, 0}, F4{1, 1, 1, 1}, F4{-1, -1, 0}, F4{1, -1, 1, 1}}) {
                V3 p = actuate(v, aim) - b.centre;
                if (!(std::abs(p.x) < b.half.x + .00001 && std::abs(p.y) < b.half.y + .00001 &&
                      std::abs(p.z) < b.half.z + .00001)) {
                    throw std::runtime_error("Control exceeds its bounds");
                }
            }
        }
        index += b.count;
    }
    if (index != m.indices.size()) {
        throw std::runtime_error("Unused indices");
    }

    ApproachTrack track;
    for (bool stress : {false, true}) {
        size_t submitted = 0, calls = 0;
        for (int i = 0; i < track.samples; ++i) {
            auto v = track.sample(i / double(track.hz));
            auto c = v.camera;
            const auto &axes = v.cabin.axes;
            if (stress) {
                auto spin = orientation(1.1 * std::sin(i * .15), .75 * std::cos(i * .19), i * .13);
                c.axes = {axes.world(spin.right), axes.world(spin.forward), axes.world(spin.up)};
                c.eye += axes.world({.10 * std::cos(i * .28), .12 * std::sin(i * .73),
                                     -.15 * std::cos(i * .11)});
                c.verticalFov = 2 * std::atan(std::tan(c.verticalFov * .5) / (i % 2 ? .55 : 6.));
                c.offsetX = .004 * std::cos(i * .23);
                c.offsetY = .004 * std::sin(i * .35);
                v.aim = {float(std::cos(i)), float(std::sin(i)), float(i % 2), float((i / 2) % 2)};
            }
            double aspect = stress && i % 3 == 0 ? 1. : 16. / 9.;
            auto lens = c.lens(aspect);
            auto eye = axes.local(c.eye - v.cabin.centre);
            std::vector<bool> live(m.batches.size());
            traveler::visible(m.batches, c, aspect, axes, eye, [&](uint32_t start, uint32_t count) {
                calls++;
                submitted += count;
                for (size_t j = 0; j < live.size(); ++j) {
                    auto &b = m.batches[j];
                    if (b.first >= start && b.first + b.count <= start + count) {
                        live[j] = true;
                    }
                }
            });
            for (size_t j = 0; j < live.size(); ++j) {
                if (live[j]) {
                    continue;
                }
                auto &b = m.batches[j];
                unsigned mask = 31;
                for (unsigned k = b.first; k < b.first + b.count; ++k) {
                    auto &vertex = m.vertices[m.indices[k]];
                    V3 p = axes.world(actuate(vertex, v.aim) - eye);
                    mask &= reject(lens, p);
                }
                if (!mask) {
                    throw std::runtime_error("Rejected geometry reaches frustum");
                }
            }
        }
        std::printf("%d %s poses, %.1f%% triangles submitted in %.2f draws/frame\n", track.samples,
                    stress ? "stress" : "recorded", 100. * submitted / (track.samples * index),
                    double(calls) / track.samples);
    }
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
