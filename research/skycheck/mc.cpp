#include "path.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string_view>

namespace {
using namespace skycheck;
using fly::deg;
using fly::rad;

constexpr double obs = .9857964, localSun = .777146;

struct Case {
    const char *name;
    double h, sun, elevation, azimuth;
};
constexpr Case angular[]{
    {"lake", 0., 51., 10.28, 10.21}, {"eye", obs, 51., 10.28, 10.21},
    {"near", 0., 51., 28.08, 8.20},  {"glint", 0., 51., 51., 0.},
    {"side", 0., 51., 30., 90.},    {"back", obs, 51., 15., 180.},
    {"low", .01, 7., 8., 10.},      {"glow", .01, 2., 2., 0.},
    {"horizon", 1., 7., -.99, 90.}, {"zenith", 5., 30., 90., 0.},
    {"high", 12., 51., 0., 180.},   {"dusk", 2., -2., 4., 0.},
    {"purple", 2., -2., 4., 180.},  {"day", 0., 88., 15., 0.}
};

struct Aerial { const char *name; double length, mu, nu; };
constexpr Aerial paths[]{
    {"crowns", 2.862339, -.276240, .349751},
    {"field", 1.935024, -.506238, .088456},
    {"pasture", 2.169376, -.445177, .144298},
};

struct Reading {
    Moment first, later, all;
    double exact, approx, direct;
    void add(Transport::Result r, double scale = 1.) {
        first.add(scale * r.first);
        later.add(scale * r.later);
        all.add(scale * (r.first + r.later));
    }
};

struct Lab {
    Profile p;
    std::unique_ptr<SolarMap<512>> beam = std::make_unique<SolarMap<512>>();
    Sun sun;
    Scatter j;
    int n;
    uint64_t seed = 121852;
    Lab(Profile test, int count) : p(test), n(count) {
        solar(*beam, p);
        setup(sun, j, p);
    }

    // One observer direction. Report the single-scatter Monte Carlo check
    // and use a much lower-noise deterministic value for that term.
    void radiance(Case c) {
        Samples rng{++seed};
        Ray ray{c.h, std::sin(rad(c.elevation)), std::sin(rad(c.sun)), std::cos(rad(c.azimuth))};
        V3 v{horizontal(ray.mu)*ray.azimuth, horizontal(ray.mu)*horizontal(ray.azimuth), ray.mu};
        V3 direction{horizontal(ray.sun),0.,ray.sun};
        V3 origin{0.,0.,radius+ray.h};
        auto deterministic = integrate(p, *beam, Approx{j}, ray, 8192);
        auto approx = integrate(p, sun, Approx{j}, ray, 4096);
        for (int k = 0; k < 3; ++k) {
            Transport transport(p,*beam,k);
            Reading m{};
            m.exact = band(deterministic.single,k);
            m.direct = band(approx.single,k);
            m.approx = band(approx.total(),k);
            for (int i = 0; i < n; ++i) m.add(transport.walk(rng, origin, v, direction));
            report("L", c.name, k, m, true);
        }
    }

    // Cosine-weighted sky and spherical mean are different radiometric quantities.
    void flux(Case c) {
        Samples rng{++seed};
        double mu = std::sin(rad(c.sun));
        V3 direction{horizontal(mu),0.,mu};
        V3 origin{0.,0.,radius+c.h};
        auto approxJ = j.atHeight(c.h,mu);
        auto approxE = diffuse(p,sun,Approx{j},c.h,mu,64,80,96);
        for (int k = 0; k < 3; ++k) {
            Transport transport(p,*beam,k);
            Reading mean{}, cosine{};
            mean.approx = band(approxJ,k);
            cosine.approx = band(approxE,k);
            for (int i = 0; i < n; ++i) {
                auto d = rng.around(fly::zenith, 2*rng() - 1);
                mean.add(transport.walk(rng,origin,d,direction));
                auto e = rng.around(fly::zenith, std::sqrt(rng()));
                cosine.add(transport.walk(rng,origin,e,direction));
            }
            report("J", c.name, k, mean, false);
            report("E", c.name, k, cosine, false);
        }
    }

    // Integrate the second and later orders over a finite sightline.
    void aerial(Aerial a) {
        Samples rng{++seed};
        V3 sunDir{horizontal(localSun),0.,localSun};
        double dx = (a.nu - a.mu*localSun)/sunDir.x;
        V3 v{dx, std::sqrt(1-dx*dx-a.mu*a.mu), a.mu};
        V3 p0{0.,0.,radius+obs};
        auto angle = phase(a.nu, p.g);
        constexpr int N = 128;
        struct Segment {
            V3 pos;
            double weight;
            Transport::Medium air;
        };
        std::array<Segment,N> path;
        for (int k = 0; k < 3; ++k) {
            Transport transport(p,*beam,k);
            Reading m{};
            double t = 1;
            for (int i = 0; i < N; ++i) {
                V3 pos = p0 + v * (a.length * (i + .5)/N);
                double h = length(pos)-radius, sunCos = dot(pos,sunDir)/(radius+h);
                auto air = transport.medium(h);
                double tr = std::exp(-air.loss * a.length / N);
                double w = t * (1-tr) / air.loss;
                path[i] = {pos, w*N*air.scatter(), air};
                m.approx += w * air.scatter() * band(j.atHeight(h,sunCos),k);
                m.direct += w * (angle.ray * air.r + angle.particle * air.m) *
                            band(beam->atHeight(h,sunCos),k);
                t *= tr;
            }
            for (int i = 0; i < n; ++i) {
                auto &s = path[int(rng()*N)];
                V3 d = transport.scatter(rng, v, s.air);
                m.add(transport.walk(rng,s.pos,d,sunDir),s.weight);
            }
            report("A", a.name, k, m, false);
        }
    }

    void report(const char *op, const char *test, int k, const Reading &m, bool exactSingle) const {
        double scale = 1000 * band(tint,k);
        double value = exactSingle ? m.exact + m.later.mean() : m.all.mean();
        double uncertainty = exactSingle ? m.later.error() : m.all.error();
        double z = exactSingle && m.first.error() > 0. ?
                   (m.first.mean()-m.exact) / m.first.error() : 0.;
        std::printf("%s,%s,%d,%.8f,%.8f,%.8f,%.8f,%+.6f,%+.4f,%.8f,%.8f\n", op, test, k,
                    m.direct*scale, m.approx*scale, value*scale, uncertainty*scale, stop(value,m.approx),
                    z, m.first.mean()*scale, m.later.mean()*scale);
        std::fflush(stdout);
        if (!std::isfinite(value) || value < 0 || std::abs(z)>7)
            throw std::runtime_error("Transport consistency failure");
    }
};
} // namespace

int main(int argc, char **argv) try {
    if (argc < 4) throw std::runtime_error("skyref profile group samples");
    std::string_view profile = argv[1], group = argv[2];
    int count = std::atoi(argv[3]);
    if (count < 1000 || count > 10000000) throw std::runtime_error("Expected 1k–10M paths");
    auto p = clear;
    if (profile == "coastal") p = coastal;
    else if (profile == "summer") p = aerosol(.085,1.2);
    else if (profile == "dark") p.ground = .075;
    else if (profile != "clear") throw std::runtime_error("Unknown profile");
    Lab lab(p,count);
    std::puts("type,case,band,direct,approx,ref,stderr,dEV,zSingle,first,higher");
    if (group == "aerial") {
        for (auto c : paths) lab.aerial(c);
    } else if (group == "angular") {
        for (auto c : angular) lab.radiance(c);
    } else if (group == "flux") {
        for (int i : {0,1,6,7,9,10,11,13}) lab.flux(angular[i]);
    } else throw std::runtime_error("Unknown group");
} catch (const std::exception &e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
}
