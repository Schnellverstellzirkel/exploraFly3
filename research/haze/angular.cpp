#include "../skycheck/medium.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <vector>

using namespace skycheck;

namespace {
constexpr int directions = 128, bins = 256, points = 8;
constexpr double weight = 1. / (directions * bins);

struct Hit {
    float distance, r, g, b, visibility;
};

static_assert(sizeof(Hit) == 20);

struct Site {
    std::string name;
    int index;
    double distance, eyeHeight, h, solar;
    V3 ray, sun, glint;
};

Site readSite(std::ifstream &csv) {
    std::string row;
    std::getline(csv, row);
    std::replace(row.begin(), row.end(), ',', ' ');
    std::istringstream input(row);
    Site s{};
    double x, y, c;
    input >> s.name >> s.index >> x >> y >> s.distance >> s.eyeHeight >> s.ray.x >> s.ray.y >>
        s.ray.z >> s.sun.x >> s.sun.y >> s.sun.z >> c >> s.h >> s.solar >> s.glint.x >> s.glint.y >>
        s.glint.z;
    if (!input || std::abs(c - dot(s.ray, s.sun)) > .001) {
        throw std::runtime_error("Bad angular site");
    }
    s.ray = unit(s.ray);
    s.sun = unit(s.sun);
    return s;
}

struct Arc {
    V3 surface, gas;
};

struct Solver {
    Sun beam;
    Scatter bounce;
    int intervals;

    explicit Solver(double albedo, int n) : intervals(n) {
        Profile p = clear;
        p.ground = albedo;
        beam.build();
        isotropic(beam, bounce, p);
    }

    // The true transmittance and the first collision are integrated on
    // each incoming ray. Higher-order collisions use a homogeneous distant
    // surface under a free sky. Ground in the map replaces that boundary.
    Arc incoming(const Site &s, double mu, double c, const Hit &hit, bool shortPath) const {
        double r = radius + s.h;
        bool mapped = hit.distance >= 0, ground = mu < horizon(s.h);
        double total = mapped ? hit.distance : boundary(s.h, mu, ground);
        int n = (shortPath && mapped) ? 1 : intervals;
        V3 T = white, source{};
        auto p = phase(c, clear.g);
        double previous = 0.;
        for (int i = 1; i <= n; ++i) {
            double t = double(i) / n;
            double end = total * t * (mapped ? 1. : ground ? 2. - t : t);
            double distance = .5 * (end + previous);
            double z = std::max(0., std::sqrt(r * r + distance * (2 * r * mu + distance)) - radius);
            double sunZ = (r * s.solar + distance * c) / (radius + z);
            auto m = clear.at(z);
            V3 dt = expMinus(m.extinction * (end - previous));
            V3 light = hadamard(beam.atHeight(z, sunZ), p.apply(m)) +
                       hadamard(bounce.atHeight(z, sunZ), m.scatter());
            source += hadamard(T, hadamard(light, divide(white - dt, m.extinction)));
            T = hadamard(T, dt);
            previous = end;
        }
        return {hadamard(T, {hit.r, hit.g, hit.b}), source};
    }
};

enum Component { Surface, Glint, Low, High, Combined, Isotropic, Simple, Count };

struct Result {
    V3 value[Count]{};

    void add(const Site &s, const std::vector<Hit> &map, const Solver &model, V3 &T) {
        double dt = s.distance / points;
        auto m = clear.at(s.h);
        auto tr = expMinus(m.extinction * dt);
        auto path = hadamard(T, divide(white - tr, m.extinction));
        path = hadamard(path, tint);
        T = hadamard(T, tr);
        auto scale = [&](V3 dir) {
            return hadamard(path, phase(dot(s.ray, dir), clear.g).apply(m));
        };
        auto glint = scale({s.sun.x, s.sun.y, -s.sun.z});
        value[Glint] += hadamard(glint, s.glint);
        auto diffuse = hadamard(path, m.scatter());
        V3 incident = s.glint / (4 * pi);
        V3 coarse = incident;
        V3 basis = unit(V3{s.sun.x, s.sun.y, 0.});
        V3 side = cross(fly::zenith, basis);
        V3 observer = fly::zenith * (radius + s.eyeHeight) + s.ray * (dt * (s.index + .5));
        auto vertical = unit(observer);
        for (int i = 0; i < directions; ++i) {
            double a = 2 * pi * i / directions;
            V3 horizontal = basis * std::cos(a) + side * std::sin(a);
            for (int j = 0; j < bins; ++j) {
                double mu = 2. * (j + .5) / bins - 1.;
                V3 dir = horizontal * std::sqrt(1. - mu * mu) + fly::zenith * mu;
                auto &hit = map[i * bins + j];
                auto radial = dot(dir, vertical), solar = dot(dir, s.sun);
                auto q = model.incoming(s, radial, solar, hit, false);
                auto k = scale(dir) * (4 * pi * weight);
                value[Surface] += hadamard(k, q.surface);
                value[hit.distance >= 0 ? Low : High] += hadamard(k, q.gas);
                incident += (q.gas + q.surface) * weight;
                if (hit.distance >= 0) {
                    q = model.incoming(s, radial, solar, hit, true);
                }
                coarse += (q.gas + q.surface) * weight;
            }
        }
        value[Isotropic] += hadamard(diffuse, incident);
        value[Simple] += hadamard(diffuse, coarse);
    }
};
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2 || argc > 4) {
        throw std::runtime_error("haze-angular PREFIX [albedo=.075] [steps=24]");
    }
    std::string prefix = argv[1];
    double albedo = argc > 2 ? std::atof(argv[2]) : .075;
    int steps = argc > 3 ? std::atoi(argv[3]) : 24;
    if (albedo < 0. || albedo > 1. || steps < 4 || steps > 128) {
        throw std::runtime_error("Bad arguments");
    }
    Solver solver(albedo, steps);
    std::ifstream csv(prefix + ".csv"), binary(prefix + ".f32", std::ios::binary);
    std::string row;
    std::getline(csv, row);
    std::vector<Hit> samples(directions * bins);
    printf("Secondary radiance x1000, far albedo %.4f, %d steps · adapted from © Kartverket CC BY "
           "4.0\n",
           albedo, steps);
    for (int path = 0; path < 3; ++path) {
        Result result;
        V3 through = white;
        for (int i = 0; i < points; ++i) {
            auto s = readSite(csv);
            if (i == 0) {
                printf("%s\n", s.name.c_str());
            }
            if (i != s.index || !binary.read(reinterpret_cast<char *>(samples.data()),
                                             samples.size() * sizeof(Hit))) {
                throw std::runtime_error("Invalid angular bins");
            }
            result.add(s, samples, solver, through);
        }
        constexpr const char *names[] = {"surface",  "glint",     "lower air",   "sky",
                                         "weighted", "isotropic", "one low step"};
        for (int i = 0; i < Combined; ++i) {
            result.value[Combined] += result.value[i];
        }
        for (int i = 0; i < Count; ++i) {
            auto v = result.value[i] * 1000.;
            printf("  %-12s  %.6f %.6f %.6f\n", names[i], v.x, v.y, v.z);
            if (!std::isfinite(length(v))) {
                throw std::runtime_error("Non-finite light");
            }
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
