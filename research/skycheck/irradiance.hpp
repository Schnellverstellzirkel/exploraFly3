#pragma once
#include "medium.hpp"

namespace skycheck {
// Hemispherical irradiance divided by pi. This distinct table deliberately
// keeps the same altitude and solar mapping as air::Scatter. It is CPU-only.
// Rectangular angular integration is replaced by phase-weighted solar
// interpolation over azimuth. Path geometry is shared across solar elevations.
struct Irradiance : Scatter {
    struct Ring {
        Phase mean{};
        Phase cosine{};
    };

    // The local solar cosine along the view ray varies affinely in cos(phi).
    // For a linear incident field the zeroth and first azimuthal moments of
    // the phase function give the exact convolution. Sample the Sun table at
    // each component's centre of mass, weighted into a single lookup.
    template <int Elev = 12, int Steps = 16, int Az = 32>
    void build(const Sun &beam, const Scatter &source, const Profile &p) {
        LightGrid light;
        constexpr double delta = pi / (2 * Elev);
        std::fill(pixels.begin(), pixels.end(), fly::F4{});
        for (int j = 0; j < Elev; ++j) {
            double theta = (j + .5) * delta;
            double mu = std::sin(theta), side = std::cos(theta);
            // Exact projected area between the ring's two elevations.
            double weight = std::sin(2 * theta) * std::sin(delta);
            Ring ring[width]{};
            for (int a = 0; a < Az; ++a) {
                double lateral = std::cos(pi * (a + .5) / Az);
                for (int x = 0; x < width; ++x) {
                    auto f = phase(light.up[x] * mu + light.side[x] * side * lateral, p.g);
                    ring[x].mean.ray += f.ray / Az;
                    ring[x].mean.particle += f.particle / Az;
                    ring[x].cosine.ray += lateral * f.ray / Az;
                    ring[x].cosine.particle += lateral * f.particle / Az;
                }
            }

            for (int y = 0; y < height; ++y) {
                double h = light.altitude(y), r = radius + h;
                double length = toSpace(h,mu), start = 0;
                V3 T = white, sum[width]{};
                for (int i = 1; i <= Steps; ++i) {
                    double f = double(i) / Steps, end = length * f * f;
                    double d = .5 * (start + end), dt = end - start;
                    start = end;
                    double distance = std::sqrt(r * r + d * (2 * r * mu + d));
                    double z = std::max(0.,distance - radius);
                    auto medium = p.at(z);
                    V3 tr = expMinus(medium.extinction * dt);
                    auto w = hadamard(T, divide(white - tr, medium.extinction)) * weight;
                    auto k = hadamard(w, medium.scatter());
                    T = hadamard(T,tr);
                    double up = (r + d * mu) / distance;
                    double sideStep = d * side / distance;
                    for (int x = 0; x < width; ++x) {
                        auto &moments = ring[x];
                        auto angular = moments.mean.apply(medium);
                        double projected = (moments.cosine.ray * medium.molecular.y +
                                            moments.cosine.particle * medium.aerosol.y) /
                                           angular.y;
                        double m = up * light.up[x];
                        auto primary = beam.atHeight(z,m + sideStep * light.side[x] * projected);
                        auto secondary = source.atHeight(z,m);
                        sum[x] += hadamard(w, hadamard(primary, angular)) + hadamard(k,secondary);
                    }
                }
                for (int x = 0; x < width; ++x) {
                    auto &v = at(x,y);
                    v = pack(v.xyz() + sum[x], 1.);
                }
            }
        }
    }
};
} // namespace skycheck
