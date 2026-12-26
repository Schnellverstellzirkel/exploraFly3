#include "projection.hpp"
#include <cstdio>

namespace {
struct PointSample {
    Receiver r;
    double pixelArea;
};

// First visible surface on the neutral airframe, viewed from the pilot's eye.
struct CameraRay {
    CpuRay ray;
    const CpuTriangle *first{};
    double near = 3.;

    void visit(const CpuTree &tree, uint32_t index = 0) {
        auto &node = tree.nodes[index];
        if (!node.hit(ray)) {
            return;
        }
        if (node.left) {
            visit(tree, node.left);
            visit(tree, node.right);
            return;
        }
        for (uint32_t i = node.begin; i < node.end; ++i) {
            auto &t = tree.faces[i];
            if (dot(t.n, ray.d) >= 0. || !t.blocks(ray)) {
                continue;
            }
            double distance = dot(t.n, t.a - ray.p) / dot(t.n, ray.d);
            if (distance > .035 && distance < near) {
                near = distance;
                first = &t;
            }
        }
    }
};

std::vector<PointSample> inspect(const Model &m, const CpuTree &tree, double yaw, double elevation,
                                 double fov, unsigned count) {
    auto axes = orientation(rad(yaw), rad(elevation));
    double tangent = std::tan(rad(fov) * .5);
    std::mt19937 rng(1739);
    auto coordinate = [&]() { return tangent * ((rng() + .5) / 2147483648. - 1.); };
    std::vector<PointSample> out;
    for (unsigned i = 0; i < count; ++i) {
        double vSample = coordinate(), hSample = coordinate();
        V3 d = axes.forward + axes.right * (hSample * 16. / 9.) + axes.up * vSample;
        CameraRay view{{eye, d, {1. / d.x, 1. / d.y, 1. / d.z}}};
        view.visit(tree);
        if (!view.first) {
            continue;
        }
        V3 p = eye + d * view.near;
        const auto &t = *view.first;
        double u = dot(cross(t.b - p, t.c - p), t.n) / norm2(t.n);
        double v = dot(cross(t.c - p, t.a - p), t.n) / norm2(t.n);
        auto n = [&](int j) { return m.vertices[m.indices[t.first + j]].normal.xyz(); };
        V3 normal = unit(n(0) * u + n(1) * v + n(2) * (1. - u - v));
        double pixelWidth = 2. * view.near * tangent / 1080.;
        out.push_back(
            {{p, normal, unit(t.n), true}, pixelWidth * pixelWidth / std::abs(dot(d, unit(t.n)))});
    }
    return out;
}

void pack(Projection &p) {
    double offset = dot(p.centre, p.L);
    for (float &v : p.z) {
        if (v < -1.e5) {
            continue;
        }
        double q = std::round(((v * p.step + offset) / 15.75 + .5) * 65535.);
        v = float(((q / 65535. - .5) * 15.75 - offset) / p.step);
    }
}

// CPU reconstruction with the full pixel footprint and the same D16 depth
// span for both windows. This independent scalar loop has no gather shortcuts.
double visibility(const PointSample &point, const Projection &p, bool focused, bool soft) {
    const auto &r = point.r;
    double nl = dot(r.normal, p.L);
    double area = point.pixelArea * std::abs(dot(r.facet, p.L)) / (p.step * p.step);
    double raw = 1. - p.plane(r, .16, 0., .25, true);
    if (area >= .75) {
        return 1. - raw;
    }
    V3 q = p.uvw(r.p + r.normal * (.25 * p.step * std::sqrt(std::max(0., 1. - nl * nl))));
    int x = int(std::floor(q.x)), y = int(std::floor(q.y));
    auto weights = [](double f) {
        return std::array<double, 6>{1. - f, 2. - f, 2., 2., 1. + f, f};
    };
    auto wx = weights(q.x - x), wy = weights(q.y - y);
    double sum = 0., gap = 0., bounded = 0.;
    for (int j = 0; j < 6; ++j) {
        for (int i = 0; i < 6; ++i) {
            int tx = std::clamp(x + i - 2, 0, p.size - 1),
                ty = std::clamp(y + j - 2, 0, p.size - 1);
            double h = (p.z[ty * p.size + tx] - q.z) * nl + (x + i - 2 - q.x) * dot(r.normal, p.x) +
                       (y + j - 2 - q.y) * dot(r.normal, p.y);
            double w = wx[i] * wy[j] * Projection::blend(.16, .32, h);
            sum += w;
            bounded += w * std::clamp(h, 0., 1.5);
            gap += w * h;
        }
    }
    double mean = sum / 64.;
    double blend = Projection::blend(.32, 1.1, bounded / std::max(2., sum)) *
                   (1. - Projection::blend(.55, .75, std::abs(raw - mean))) *
                   (1. - Projection::blend(.3, .75, area));
    double radius = .00465 * gap / std::max(.001, sum * nl);
    double edge =
        focused && soft ? std::lerp(.285, .028, Projection::blend(.85, 2.4, radius)) : .285;
    return 1. - std::lerp(raw, Projection::blend(edge, 1. - edge, mean), blend);
}

struct Score {
    Metric error;
    size_t dark{}, bright{};

    void add(double truth, double value, double cosine) {
        double d = (value - truth) * cosine;
        error.add(d);
        dark += d < -.25;
        bright += d > .25;
    }

    void report(const char *view, const char *label) const {
        printf("%s %s n %zu rms %.5f bias %+.5f dark %zu bright %zu\n", view, label, error.n,
               error.rmse(), error.bias(), dark, bright);
    }
};

struct View {
    const char *name;
    std::vector<PointSample> points;
    Score world{}, tight{}, physical{};

    void measure(const CpuTree &tree, const Projection &wide, const Projection &focus) {
        for (auto &site : points) {
            const auto &r = site.r;
            double cosine = dot(r.normal, wide.L);
            if (cosine < .01) {
                continue;
            }
            double truth = 0.;
            constexpr unsigned rays = 19;
            for (unsigned i = 0; i < rays; ++i) {
                double phi = 2.39996323 * i, R = .00465 * std::sqrt((i + .5) / rays);
                V3 d = unit(wide.L + (wide.x * std::cos(phi) + wide.y * std::sin(phi)) * R);
                if (dot(d, r.facet) > 0. &&
                    !tree.hit({r.p + r.facet * 4.e-6, d, {1. / d.x, 1. / d.y, 1. / d.z}})) {
                    truth += 1. / rays;
                }
            }
            double a = visibility(site, wide, false, false);
            world.add(truth, a, cosine);
            V3 q = focus.uvw(r.p);
            double distance = std::max(std::abs((q.x + .5) / focus.size - .5),
                                       std::abs((q.y + .5) / focus.size - .5));
            double f = Projection::blend(.43, .49, distance);
            double b = f < 1. ? std::lerp(visibility(site, focus, true, false), a, f) : a;
            double c = f < 1. ? std::lerp(visibility(site, focus, true, true), a, f) : a;
            tight.add(truth, b, cosine);
            physical.add(truth, c, cosine);
        }
    }
};
} // namespace

int main(int argc, char **argv) {
    auto mesh = build();
    mesh.indices.erase(mesh.indices.begin() + mesh.hull, mesh.indices.begin() + mesh.pilot);
    mesh.inside -= mesh.pilot - mesh.hull;
    mesh.pilot = mesh.hull;
    CpuTree tree(mesh);
    unsigned samples = argc > 1 ? std::max(64, std::atoi(argv[1])) : 2048;
    int side = argc > 2 ? std::clamp(std::atoi(argv[2]), 512, 3072) : 2048;
    View shots[] = {{"forward", inspect(mesh, tree, 0, -6.5, 65, samples)},
                    {"gauges", inspect(mesh, tree, 0, -31, 32, samples)},
                    {"dial", inspect(mesh, tree, -6.5, -25, 10, samples)},
                    {"zoom", inspect(mesh, tree, -6.5, -25, 4, samples)},
                    {"side", inspect(mesh, tree, 36, -35, 42, samples)}};
    for (auto sun : {V3{0, -1, .42}, V3{-.23, -1, .38}, V3{1, -.28, .17}, V3{-1, .5, 1.7},
                     V3{.1, .07, 1}, V3{.05, -1, 1.25}, V3{-.5, -.87, 1.43}, V3{-1, -.18, .8}}) {
        Projection wide(unit(sun), 1536, 15.75, {}, tree, UINT32_MAX);
        Projection focus(unit(sun), side, 2.25, {0., .08, 1.04}, tree, UINT32_MAX);
        pack(wide);
        pack(focus);
        for (auto &shot : shots) {
            shot.measure(tree, wide, focus);
        }
    }
    for (auto &shot : shots) {
        shot.world.report(shot.name, "global");
        shot.tight.report(shot.name, "focused");
        shot.physical.report(shot.name, "solar");
    }
}
