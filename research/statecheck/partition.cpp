// Independent double-precision differential and covariance checks for the
// three-window spectrum. No GPU or game assets are required.
#include "space.hpp"
#include <array>
#include <cstdio>
#include <random>

namespace {
using namespace fly;
constexpr double root = .86602540378443864676;
double radius=2./3.;

struct Site {
    int x, y;
    double basis, v, w;
    V3 derivative;
};

using Patch = std::array<Site, 3>;

Patch coordinates(V3 p) {
    double y = p.y / root, x = p.x - .5 * y;
    int a = int(std::floor(x)), b = int(std::floor(y));
    x -= a;
    y -= b;
    int d = 1;
    if (x + y > 1.) {
        ++a;
        ++b;
        x = 1. - x;
        y = 1. - y;
        d = -1;
    }
    Patch k{{{a, b, 1. - x - y}, {a + d, b, x}, {a, b + d, y}}};
    V3 e[]{d * V3{-1, -.5 / root, 0}, d * V3{1, -.5 / root, 0}, d * V3{0, 1. / root, 0}};
    double mixed = 1.5 * k[0].basis * x * y, ss = 0.;
    V3 dg = 1.5 * (x * y * e[0] + k[0].basis * y * e[1] + k[0].basis * x * e[2]), dn{};
    for (int i = 0; i < 3; i++) {
        auto &s = k[i];
        if(radius>0.) {
            V3 q=p-V3{s.x+.5*s.y,root*s.y,0.};
            double t=std::max(0.,radius*radius-norm2(q));
            s.v=t*t;
            s.derivative=q*(-4.*t);
        }else {
            double u = s.basis;
            s.v = u * (u * u + mixed);
            s.derivative = (3. * u * u + mixed) * e[i] + u * dg;
        }
        ss += s.v * s.v;
        dn += s.v * s.derivative;
    }
    double n = std::sqrt(ss);
    for (auto &s : k) {
        s.w = s.v / n;
        s.derivative = (s.derivative - dn * (s.v / ss)) / n;
    }
    return k;
}

double common(const Patch &a, const Patch &b) {
    double dot = 0.;
    for (auto u : a) {
        for (auto v : b) {
            if (u.x == v.x && u.y == v.y) {
                dot += u.w * v.w;
            }
        }
    }
    return dot;
}

std::pair<double, V3> height(V3 p) {
    double h = 0.;
    V3 gradient{};
    for (auto a : coordinates(p)) {
        double sample = std::sin(.72 * a.x + 1.47 * a.y + 1.72);
        h += sample * a.w;
        gradient += sample * a.derivative;
    }
    return {h, gradient};
}
} // namespace

int main() {
    std::mt19937 rng(1735u);
    auto sample = [&]() { return (rng() + .5) / 4294967296.; };
    double err = 0., slope = 0., value = 0., derivative = 0., sum = 0.;
    for (int n = 0; n < 100000; n++) {
        V3 p{sample() * 4. - 2., sample() * 4. - 2., 0};
        auto [h, g] = height(p);
        (void)h;
        constexpr double delta = 1.e-6;
        for (V3 axis : {east, north}) {
            double ref =
                (height(p + axis * delta).first - height(p - axis * delta).first) / (2. * delta);
            err = std::max(err, std::abs(ref - dot(g, axis)));
        }
        double norm = 0., energy = 0.;
        for (auto w : coordinates(p)) {
            norm += w.w * w.w;
            energy += norm2(w.derivative);
        }
        sum = std::max(sum, std::abs(norm - 1.));
        slope += energy;
        for (V3 edge : {east, V3{.5, root, 0}, V3{-.5, root, 0}}) {
            V3 q = edge * sample(), normal = cross(zenith, edge);
            auto u = height(q + normal * 1.e-8);
            auto v = height(q - normal * 1.e-8);
            value = std::max(value, std::abs(u.first - v.first));
            derivative = std::max(derivative, length(u.second - v.second));
        }
    }
    std::printf("max |sum w²−1| %.6g, gradient error %.6g\n", sum, err);
    std::printf("max opposite-edge value %.6g gradient %.6g at ±1e-8\n", value, derivative);
    slope /= 100000.;
    std::printf("mean gradient energy %.6g\n", slope);
    for (double support : {0.,.59,.60,.625,.64,.65,2./3.,.70,.75,.80,root}) {
        constexpr double span=.75;
        radius=support;
        double x = 0., y = 0., peak = 0.,energy=0.,maxEnergy=0.,reads=0.;
        for (int n = 0; n < 100000; n++) {
            V3 p{sample() * 2., sample() * 2., 0};
            auto a = coordinates(p);
            double local=0.;
            for(auto w:a) {
                local+=norm2(w.derivative);
                reads+=w.w>0.;
            }
            energy+=local;
            maxEnergy=std::max(maxEnergy,local);
            double u = common(a, coordinates(p + east / span)),
                   v = common(a, coordinates(p + north / span));
            x += u;
            y += v;
            peak = std::max({peak, u, v});
        }
        std::printf("radius %.4f  reads %.4f  overlap x %.7f  y %.7f  peak %.6f  gradient energy mean %.5f max %.5f\n", support,
                    reads/100000.,x / 100000., y / 100000., peak, energy/(100000.*span*span),maxEnergy/(span*span));
    }
    return sum < 1.e-12 && err < 1.e-7 && value < 1.e-12 && derivative < 1.e-5 ? 0 : 1;
}
