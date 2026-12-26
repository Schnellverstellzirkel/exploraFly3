#include "integrate.hpp"
#include "irradiance.hpp"
#include <chrono>
#include <cstdio>
#include <vector>
#include <memory>

namespace {
using namespace skycheck;
using Time = std::chrono::steady_clock;
struct Errors {
    double squared{}, peak{}, peakAbs{};
    int count{};
    void add(V3 predicted, V3 reference) {
        double absolute = length(predicted-reference);
        double rel = absolute / std::max(.00025, length(reference));
        peakAbs = std::max(peakAbs,absolute);
        peak = std::max(peak,rel);
        squared += rel * rel;
        ++count;
    }
    void print() const {
        std::printf("  %5.2f %% RMS %5.2f %% peak (%7.5f abs)",100*std::sqrt(squared/count),
                    100*peak,peakAbs);
    }
};
struct Test {
    double h, mu;
    V3 ref;
};

template <int E, int S>
void bench(const Profile &p, const Sun &sun, const Scatter &source, const std::vector<Test> &tests) {
    Irradiance result;
    std::vector<double> times;
    for (int i = 0; i < 11; ++i) {
        auto start = Time::now();
        result.build<E,S>(sun,source,p);
        times.push_back(std::chrono::duration<double,std::milli>(Time::now()-start).count());
    }
    std::sort(times.begin(),times.end());
    Errors day, low;
    for (auto &t : tests) {
        auto estimated = result.atHeight(t.h,t.mu);
        (t.mu > .1 ? day : low).add(estimated,t.ref);
    }
    std::printf("%2d × %2d build %6.3f ms median, %6.3f max · day",E,S,times[5],times[10]);
    day.print();
    std::printf(" · low");
    low.print();
    std::puts("");
}

void check(const Profile &p) {
    Sun sun;
    Scatter source;
    setup(sun,source,p);
    std::vector<Test> tests;
    for (double h : {0.,.087,.623,.9857964,2.,4.7,9.,12.,16.}) {
        for (double elev : {-3.,-1.,0.,1.,2.,4.,7.,15.,30.,51.,65.,79.,89.9}) {
            double mu = std::sin(fly::rad(elev));
            auto ref = diffuse(p,sun,Approx{source},h,mu,42,48,64);
            tests.push_back({h,mu,ref});
        }
    }
    std::printf("Aerosol scale %.2f km τ550=%.6f, samples %zu\n",p.scale,p.aerosolLoss.y*p.scale,tests.size());
    bench<6,8>(p,sun,source,tests);
    bench<8,10>(p,sun,source,tests);
    bench<10,12>(p,sun,source,tests);
    bench<12,16>(p,sun,source,tests);
    bench<16,24>(p,sun,source,tests);
}
} // namespace
int main() {
    check(clear);
    check(coastal);
}
