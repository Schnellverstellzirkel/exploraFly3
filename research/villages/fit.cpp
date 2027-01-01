// Derived building masses © Kartverket CC BY 4.0, see research/villages/README.md.
// Offline reconstruction from registration points and paired 1 m DOM / DTM.
#include "../../tools/survey-input.hpp"
#include "roof_fit.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace gable;
using source::Canopy;
using source::N;
std::vector<Point> readPoints(const char *file) {
    std::ifstream in(file);
    double x, y;
    int type;
    std::string status;
    std::vector<Point> points;
    while (in >> x >> y >> type >> status) {
        Use use = fly::village::family(type);
        Vec p{float(x - source::lidarX), float(y - source::lidarY)};
        if (p.x < 0 || p.y < 0 || p.x >= N || p.y >= N) {
            throw std::runtime_error("Mismatched survey");
        }
        points.push_back({p, type, use});
    }
    if (!in.eof() || points.empty()) {
        throw std::runtime_error("No building points");
    }
    return points;
}

std::vector<Box> paved(const char *file) {
    std::vector<Box> roads;
    if (!file || std::string_view(file) == "-") {
        return roads;
    }
    std::ifstream in(file);
    Vec a, b;
    float width;
    std::string kind;
    Vec offset{source::lidarX - source::oldX, source::lidarY - source::oldY};
    while (in >> a.x >> a.y >> b.x >> b.y >> width >> kind) {
        if (kind != "paved" && kind != "gravel" && kind != "highway") {
            continue;
        }
        float len = (b - a).length();
        Vec middle = (a + b) * .5f - offset;
        if (len < .1f || middle.x < -len || middle.y < -len || middle.x > N + len ||
            middle.y > N + len) {
            continue;
        }
        roads.push_back({0, (b - a) * (1.f / len), middle, len * .5f, width * .5f});
    }
    if (!in.eof() || roads.empty()) {
        throw std::runtime_error("Missing or invalid lanes");
    }
    return roads;
}

void process(const Samples &sample, const std::vector<Point> &points, std::ostream &out,
             const std::vector<Box> &roads) {
    auto taken = roads;
    int index = 0, ok = 0;
    Evidence train, held;
    for (auto p : points) {
        Solver solver(sample, p);
        solver.near(taken);
        auto fit = solver.solve();
        auto b = fit.box;
        auto z = sample.ground(b.centre);
        Evidence ev;
        ev.measure(sample, b, false);
        bool valid = accept(fit, ev, p.use, z);
        if (valid) {
            for (auto &q : solver.blockers) {
                valid = valid && gap(q, b) > -.02f;
            }
        }
        if (valid) {
            ++ok;
            taken.push_back(b);
            train.measure(sample, b, false);
            held.measure(sample, b, true);
            float a = std::remainder(b.angle, pi);
            out << b.centre.x + (source::lidarX - source::oldX) << '\t'
                << b.centre.y + (source::lidarY - source::oldY) << '\t' << a << '\t' << b.a * 2
                << '\t' << b.b * 2 << '\t' << b.eave() - z << '\t' << b.peak - z << '\t' << p.type
                << '\n';
        }
        printf("%3d %c %d (%4.0f,%4.0f) %4.1fm %+.0f° %4.1fx%4.1f h%4.1f+%3.1f %4.0f %3.0f%% "
               "%3.0f%% %.2f\n",
               ++index, valid ? '+' : '-', p.type, p.centre.x + 2800, p.centre.y + 1000,
               (b.centre - p.centre).length(), fly::deg(std::remainder(b.angle, pi)), b.a * 2,
               b.b * 2, b.eave() - z, b.peak - b.eave(), fit.score, 100 * ev.fraction(),
               100 * ev.ratio(), ev.rms());
    }
    printf("Accepted %d / %zu.\n", ok, points.size());
    for (auto [name, q] : {std::pair{"training", train}, std::pair{"held", held}}) {
        if (!q.interior) {
            continue;
        }
        printf("%s %d roof cells, raised %.3f, within .65m %.3f, MAE %.3f, RMS %.3f\n", name,
               q.interior, q.fraction(), q.ratio(), q.sum / q.interior, q.rms());
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 3 || argc > 5) {
        throw std::runtime_error("villages-fit POINTS.tsv ROOFS.tsv [fold [lanes.tsv]]");
    }
    TIFFSetWarningHandler(nullptr);
    Canopy survey;
    auto points = readPoints(argv[1]);
    std::ofstream out(argv[2]);
    out << std::fixed << std::setprecision(5);
    Samples sample{survey.ground, survey.cover, N, N, argc > 3 ? std::atoi(argv[3]) : -1};
    process(sample, points, out, paved(argc > 4 ? argv[4] : nullptr));
    if (!out) {
        throw std::runtime_error("Write error");
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
