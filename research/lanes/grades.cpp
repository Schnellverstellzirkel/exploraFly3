// Compare transverse grades against the higher-resolution 1 m DTM strips.
#include "terrain.hpp"
#include "erosion.hpp"
#include "patches.hpp"
#include "../../tools/survey-input.hpp"
#include <fstream>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include <string>
using namespace fly;

namespace {
struct Distribution {
    std::vector<double> samples;
    double sum = 0., ss = 0.;

    void add(double x) {
        samples.push_back(std::abs(x));
        sum += std::abs(x);
        ss += x * x;
    }

    void print(const char *label) {
        if (samples.empty()) {
            return;
        }
        std::sort(samples.begin(), samples.end());
        auto q = [&](double value) { return samples[size_t((samples.size() - 1) * value)]; };
        std::printf(
            "%-26s %5zu mean %6.3f rms %6.3f p50 %6.3f p90 %6.3f p95 %6.3f p99 %6.3f max %6.3f\n",
            label, samples.size(), sum / samples.size(), std::sqrt(ss / samples.size()), q(.5),
            q(.9), q(.95), q(.99), q(1.));
    }
};
} // namespace

// Chord departure is half the change in gradient over the two
// five-metre samples. A constant uphill road has exactly zero departure.
void network(std::string name) {
    std::string file = "assets/" + name + ".efh";
    const char *path = file.c_str();
    Terrain field;
    field.load({&path, 1}, 1);
    Terrain baseline;
    baseline.width = baseline.height = gridSide;
    baseline.origin = field.origin;
    baseline.values = loadHeights(path);
    auto height = [](const Terrain &terrain, V3 p) {
        return erosion::ground(terrain, p.x, p.y, {}, .25).height;
    };
    std::ofstream record(".cache/lanes/"+name+"-steps.tsv");
    Distribution crossfall[2], chord[2], along[2], core[2];
    std::ifstream roads(".cache/lanes/" + name + (name == "olden" ? "-bridge.tsv" : "-metric.tsv"));
    std::string kind;
    double width;
    V3 a, b;
    while (roads >> a.x >> a.y >> b.x >> b.y >> width >> kind) {
        if (kind != "highway" && kind != "paved") {
            continue;
        }
        V3 t = unit(b - a), n = cross(zenith, t);
        double extent = std::min(2.1, width * .34);
        int pieces = std::max(1, int(std::ceil(length(b - a) / 3.)));
        for (int s = 0; s < pieces; ++s) {
            V3 p = a + (b - a) * ((s + .5) / pieces);
            if (height(baseline, p) < .20) {
                continue;
            }
            for (int i = 0; i < 2; ++i) {
                auto &f = i ? field : baseline;
                double left = height(f, p - n * extent), right = height(f, p + n * extent);
                double start = height(f, p - t * 5.), end = height(f, p + t * 5.);
                double bump = height(f, p) - .5 * (start + end);
                if(i==1)record<<p.x<<' '<<p.y<<' '<<width<<' '<<height(baseline,p)<<' '<<height(f,p)<<' '<<bump<<' '<<(right-left)/(2*extent)<<' '<<t.x<<' '<<t.y<<' '<<kind<<'\n';
                crossfall[i].add((right - left) / (2 * extent));
                along[i].add((end - start) / 10.);
                chord[i].add(bump);
                if (name == "olden" && p.x > 2810 && p.x < 6886 && p.y > 1010 && p.y < 5086) {
                    core[i].add(bump);
                }
            }
        }
    }
    if (!roads.eof()) {
        throw std::runtime_error("Missing or corrupt road input");
    }
    for (int k = 0; k < 2; k++) {
        std::printf("%s %s\n", name.c_str(), k ? "graded" : "unmodified");
        crossfall[k].print("Crossfall");
        along[k].print("Along");
        chord[k].print("10m chord departure (m)");
        core[k].print("Core chord (m)");
    }
}

int main() try {
    network("olden");
    network("fjord");
    TIFFSetWarningHandler(nullptr);
    source::Canopy survey;
    Terrain field;
    const char *path = "assets/olden.efh";
    field.load({&path, 1}, 1);
    auto observed = [&](V3 p) {
        double u = p.x - 2800.5, v = p.y - 1000.5;
        int x = int(u), y = int(v), i = x + y * source::N;
        auto at = [&](int k) {
            return std::lerp(double(survey.ground[k]), double(survey.ground[k + 1]), u - x);
        };
        return std::lerp(at(i), at(i + source::N), v - y);
    };
    auto game = [&](V3 p) {
        return erosion::ground(field, p.x, p.y, {}, double(patchSide) / patchCells).height;
    };
    std::ifstream roads(".cache/lanes/olden-bridge.tsv");
    if (!roads) {
        throw std::runtime_error("Missing primary links");
    }
    std::ofstream out(".cache/lanes/low/grades.tsv");
    Distribution observedGrade[2], gameGrade[2], discrepancy[2], observedRise[2], gameRise[2],
        datum[2];
    V3 a, b;
    std::string kind;
    double width;
    while (roads >> a.x >> a.y >> b.x >> b.y >> width >> kind) {
        if (kind != "gravel" && kind != "highway" && kind != "paved") {
            continue;
        }
        int group = kind == "gravel";
        auto t = unit(b - a), n = cross(zenith, t);
        double span = std::min(2.1, width * .34);
        int pieces = std::max(1, int(std::ceil(length(b - a) / 2.)));
        for (int j = 0; j < pieces; j++) {
            auto p = a + (b - a) * ((j + .5) / pieces);
            if (p.x < 2810 || p.x > 6886 || p.y < 1010 || p.y > 5086 || game(p) < .2) {
                continue;
            }
            double actual = (observed(p + n * span) - observed(p - n * span)) / (2 * span);
            double visual = (game(p + n * span) - game(p - n * span)) / (2 * span);
            if (std::abs(actual) > .50) {
                continue;
            }
            double s = (observed(p + t * 2.) - observed(p - t * 2.)) * .25;
            double v = (game(p + t * 2.) - game(p - t * 2.)) * .25;
            double d = observed(p) - 34.05 - game(p);
            observedGrade[group].add(actual);
            gameGrade[group].add(visual);
            observedRise[group].add(s);
            gameRise[group].add(v);
            discrepancy[group].add(visual - actual);
            datum[group].add(d);
            out << p.x << '\t' << p.y << '\t' << game(p) << '\t' << width << '\t' << kind << '\t'
                << actual << '\t' << visual << '\t' << s << '\t' << v << '\t' << d << '\n';
        }
    }
    for (int i = 0; i < 2; ++i) {
        std::printf("%s\n", i ? "Private" : "Paved");
        observedGrade[i].print("DTM 1m crossfall");
        gameGrade[i].print("Visible crossfall");
        discrepancy[i].print("Crossfall discrepancy");
        observedRise[i].print("DTM 1m along");
        gameRise[i].print("Visible along");
        datum[i].print("Vertical error offset 34.05");
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
