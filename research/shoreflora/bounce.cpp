#include "shoreflora_mesh.hpp"
#include <array>
#include <cstdio>
#include <span>
#include <vector>
#include <stdexcept>
using namespace fly;
using namespace fly::shore;

namespace {
double decode(uint32_t code) {
    return int16_t(code & 65535) / 32767.;
}

V3 point(ShapeVertex v) {
    return {decode(v.xy), decode(v.xy >> 16), decode(v.zWidth)};
}

// Orthographic projection of the exposed quantized solid. Include all
// edges crossing the support plane, then take the convex planar envelope.
std::vector<V3> silhouette(const Library &lib, int variant, V3 sun) {
    auto p = [&](int i) { return point(lib.vertices[variant * shapeVertices + lib.indices[i]]); };
    std::vector<V3> sample;
    for (int i = 0; i < shapeIndices; i += 3) {
        for (int j = 0; j < 3; ++j) {
            auto a = p(i + j), b = p(i + (j + 1) % 3);
            if (a.z >= 0.) {
                sample.push_back(a - sun * (a.z / sun.z));
                if (b.z < 0.) {
                    sample.push_back(a + (b - a) * (a.z / (a.z - b.z)));
                }
            }
        }
    }
    std::sort(sample.begin(), sample.end(),
              [](V3 a, V3 b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    std::vector<V3> out;
    auto half = [&](bool reverse) {
        size_t first = out.size();
        for (size_t i = 0; i < sample.size(); ++i) {
            V3 q = sample[reverse ? sample.size() - 1 - i : i];
            q.z = 0.;
            while (out.size() > first + 1) {
                auto p0 = out[out.size() - 2];
                if (cross(out.back() - p0, q - p0).z > 1.e-12) {
                    break;
                }
                out.pop_back();
            }
            out.push_back(q);
        }
        out.pop_back();
    };
    half(false);
    half(true);
    if (out.size() < 3 || out.size() > shapeIndices) {
        throw std::runtime_error("shadow projection");
    }
    return out;
}

// Clip to the receiver's hemisphere. Sum the signed edge angles of
// the clipped spherical polygon to obtain projected solid angle / pi.
double projected(std::span<const V3> shadow, V3 p, V3 n) {
    std::array<V3, shapeIndices + 2> directions;
    int count = 0;
    auto before = shadow.back() - p;
    double a = dot(before, n);
    for (auto vertex : shadow) {
        auto q = vertex - p;
        double b = dot(q, n);
        if ((a > 0.) != (b > 0.)) {
            directions[count++] = before + (q - before) * (a / (a - b));
        }
        if (b > 0.) {
            directions[count++] = q;
        }
        before = q;
        a = b;
    }
    if (count < 3) {
        return 0.;
    }
    before = directions[count - 1];
    double angle = 0.;
    for (int j = 0; j < count; ++j) {
        auto q = directions[j], v = cross(before, q);
        double s = length(v);
        if (s > 1.e-14) {
            angle += dot(v, n) * std::atan2(s, dot(before, q)) / s;
        }
        before = q;
    }
    return -angle / (2. * pi);
}

struct Sample {
    V3 p, n;
    double area;
    double bouncedSky{};
};

// Independent cosine-weighted quadrature. Cast one ray to the support
// plane and a second through the fourteen fracture half-spaces.
double paths(const Sample &sample, const F4 *planes, V3 sun) {
    constexpr int n = 4096;
    auto normal = sample.n;
    auto x = unit(cross(normal, std::abs(normal.z) < .8 ? zenith : east)), y = cross(normal, x);
    unsigned open = 0;
    for (int k = 0; k < n; ++k) {
        double f = (k + .5) / n;
        double phase = k * 2.399963229728653;
        auto d =
            (x * std::cos(phase) + y * std::sin(phase)) * std::sqrt(f) + normal * std::sqrt(1. - f);
        if (d.z >= 0.) {
            continue;
        }
        auto hit = sample.p - d * (sample.p.z / d.z);
        double lo = 0., hi = 1.e10;
        for (int i = 0; i < shapePlanes; ++i) {
            double q = planes[i].w - dot(planes[i].xyz(), hit);
            double b = dot(planes[i].xyz(), sun);
            if (b > 0.) {
                hi = std::min(hi, q / b);
            } else if (b < 0.) {
                lo = std::max(lo, q / b);
            } else if (q < 0.) {
                hi = -1.;
            }
        }
        open += hi <= lo;
    }
    return double(open) / n;
}

struct Row {
    float index, area, z, H, r, mu, S, T, Y, A;
};

struct Metric {
    double mass{}, bias{}, e2{}, sum{};

    void add(double w, double truth, double x) {
        mass += w;
        bias += w * (x - truth);
        e2 += w * (x - truth) * (x - truth);
        sum += w * truth;
    }

    void show(const char *what) const {
        printf("%s mean %.4f bias %.4f rms %.4f\n", what, sum / mass, bias / mass,
               std::sqrt(e2 / mass));
    }
};
} // namespace

int main(int argc, char **argv) try {
    auto lib = fractures();
    std::vector<Row> rows;
    Metric beam, ground, back, exposed, check;
    constexpr int elevations = 8, azimuths = 12;
    constexpr int count = elevations * azimuths;
    for (int shape = 0; shape < shapes; ++shape) {
        std::vector<Sample> samples;
        auto at = [&](int i) {
            return point(lib.vertices[shape * shapeVertices + lib.indices[i]]);
        };
        for (int i = 0; i < shapeIndices; i += 3) {
            V3 a = at(i), b = at(i + 1), c = at(i + 2);
            auto face = cross(b - a, c - a);
            V3 n = unit(face);
            for (int j = 0; j < 4; ++j) {
                auto p = (a + b + c) * (j == 3 ? 1. / 3. : 1. / 6.);
                if (j < 3) {
                    p += at(i + j) * .5;
                }
                if (p.z > 1.e-4) {
                    samples.push_back({p, n, length(face) / 8.});
                }
            }
        }
        double H = lib.bounds[2 * shape + 1].z;
        double r = lib.bounds[2 * shape].w;
        auto start = rows.size();
        for (int k = 0; k < count; ++k) {
            double S = std::sqrt((k / azimuths + .5) / elevations);
            auto sun = orientation(2. * pi * (k % azimuths) / azimuths + .173 * (k / azimuths),
                                   std::asin(S))
                           .forward;
            auto shadow = silhouette(lib, shape, sun);
            for (auto &s : samples) {
                double G = .5 - .5 * s.n.z;
                double T = dot(sun, s.n);
                double Y = G - projected(shadow, s.p, s.n);
                if (Y < -1.e-4 || Y > G + 1.e-4) {
                    throw std::runtime_error("invalid projected solid angle");
                }
                if (rows.size() % 2113 == 0) {
                    check.add(1., Y, paths(s, lib.planes.data() + shape * shapePlanes, sun));
                }
                s.bouncedSky += Y / count;
                if (T < 0.) {
                    back.add(s.area, Y, G);
                } else {
                    exposed.add(s.area, Y, G);
                }
                rows.push_back({float(shape), float(s.area), float(s.p.z), float(H), float(r),
                                float(s.n.z), float(S), float(T), float(Y), 0.f});
                beam.add(s.area, Y, G);
            }
        }
        for (size_t i = start; i < rows.size(); ++i) {
            auto &o = rows[i];
            o.A = float(samples[(i - start) % samples.size()].bouncedSky);
            ground.add(o.area, o.A, .5 - .5 * o.mu);
        }
    }
    printf("%zu independent polygon projections\n", rows.size());
    printf("%.0f two-segment ray bundles, 4096 rays each\n", check.mass);
    check.show("independent integration");
    if (check.e2 / check.mass > 1.e-4) {
        throw std::runtime_error("projection reference disagreement");
    }
    ground.show("sky");
    beam.show("sun");
    back.show("back");
    exposed.show("lit");
    Metric sunlight[2], skylight[2], legacy[2], freePlane[2], response[2];
    for (auto &o : rows) {
        double g = .5 - .5 * o.mu;
        double mu = o.mu;
        double z = std::max(.0001, double(o.z) / o.r);
        double reach = std::max(0., -double(o.T)) * (.85 + .45 * mu + 1.23 * z);
        double a = z * (o.S + .86) + mu * reach;
        double cosine = a / std::sqrt(std::max(1.e-10, a * a + reach * reach * (1. - mu * mu)));
        double lit = std::clamp(.5 * (cosine - mu), 0., g);
        double open = g * std::clamp(.43 + .31 * mu + .62 * z / (z + .16), 0., 1.);
        int fold = int(o.index) % 2;
        if (o.T < 0) {
            sunlight[fold].add(o.area, o.Y, lit);
        }
        skylight[fold].add(o.area, o.A, open);
        for (double q : {0., 3., 7., 12., 17.}) {
            double truth = 1. - g + .14 * (o.A + q * o.S * o.Y);
            double result = 1. - g + .14 * (open + q * o.S * lit);
            double f = std::clamp((o.z + .03) / .25, 0., 1.);
            double cavity = .43 + .57 * f * f * (3. - 2. * f);
            legacy[fold].add(o.area, truth, (.14 + .83 * (1. - g)) / .97 * cavity);
            freePlane[fold].add(o.area, truth, 1. - g + .14 * g * (1. + q * o.S));
            response[fold].add(o.area, truth, result);
        }
    }
    for (int k = 0; k < 2; ++k) {
        puts(k ? "odd shapes, validation" : "even shapes, fit");
        sunlight[k].show("shadow-side sun");
        skylight[k].show("sky access");
        legacy[k].show("legacy");
        freePlane[k].show("unshadowed plane");
        response[k].show("shadow wedge");
    }
    if (response[1].e2 / response[1].mass > .0025) {
        throw std::runtime_error("indirect light drift");
    }
    if (argc > 1) {
        auto f = std::fopen(argv[1], "wb");
        if (!f || std::fwrite(rows.data(), sizeof(Row), rows.size(), f) != rows.size() ||
            std::fclose(f)) {
            throw std::runtime_error("save observations");
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
