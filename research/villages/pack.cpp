#include "classes.hpp"
#include "terrain.hpp"
#include "villages_footing.hpp"
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <array>
#include <iomanip>

namespace {
using namespace fly;
using namespace fly::village;

uint8_t code(double value) {
    auto q = std::lround(value);
    if (q < 1 || q > 255) {
        throw std::runtime_error("Roof out of range");
    }
    return uint8_t(q);
}

uint8_t variation(int x, int y) {
    // Stable visual variation. Cabins in one small cluster tend to share finishes.
    uint32_t v = uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u;
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    return uint8_t(v);
}

// A gable fixes a ridge line but leaves the entrance side unresolved.
// Sample all 17 terrain levels using the renderer's quantized axes. A
// door above the stair range would float when the relief coarsens.
bool supported(const Terrain &field, const ContactLakes &lakes, Roof r) {
    if ((r.use != Use::home && r.use != Use::cabin) || r.length < 22 || r.eave < 32) {
        return true;
    }
    Point p{r.east / 64., r.north / 64., 0.};
    double turn = r.turn * pi / 32768.;
    auto axis = [](double x) { return std::round(x * 32767.) / 32767.; };
    V3 u{axis(std::cos(turn)), axis(std::sin(turn)), 0.};
    auto base = footing(field, &lakes, p, u, cross(zenith, u), r.length * .125,
                        r.width * .125, r.eave / 16., r.use);
    return std::all_of(base.descent.begin(), base.descent.end(),
                       [](double d) { return d >= 0. && d <= 255. / 128.; });
}

void packRoofs(const char *source, const char *dest, const char *report) {
    const char *path = "assets/olden.efh";
    Terrain t;
    t.load({&path, 1}, 1);
    resident::Runs runs;
    std::vector<Lake> bodies;
    runs.find(t, bodies);
    ContactLakes lakes;
    lakes.assign(t, runs.spans);
    std::ifstream in(source);
    if (!in) {
        throw std::runtime_error("Expected reconstruction records");
    }
    double x, y, angle, length, width, eave, peak;
    int type;
    std::ofstream out(report);
    out << std::fixed << std::setprecision(6);
    std::array<int, 5> counts{};
    std::vector<Roof> rows;
    double maxShift = 0, maxExtent = 0, maxHeight = 0, maxYaw = 0;
    while (in >> x >> y >> angle >> length >> width >> eave >> peak >> type) {
        Use use = family(type);
        V3 u{std::cos(angle), std::sin(angle), 0};
        auto slope = t.gradient(x, y);
        // Long front faces -Y, double barn doors face +X.
        double dz = dot(slope, (use == Use::home || use == Use::cabin) ? cross(u, zenith) : u);
        if (dz > 0) {
            angle += pi;
        }
        uint8_t variant =
            type == 524 ? variation(int(x / 160), int(y / 160)) : variation(int(x), int(y));
        Roof roof{int32_t(std::lround(x * 64)),
                  int32_t(std::lround(y * 64)),
                  uint16_t(std::lround(angle * 32768 / pi)),
                  code(length * 4),
                  code(width * 4),
                  code(eave * 16),
                  code((peak - eave) * 16),
                  use,
                  variant};
        if (!roof.valid()) {
            throw std::runtime_error("Implausible roof");
        }
        if (!supported(t, lakes, roof)) {
            roof.turn ^= 32768u;
            angle += pi;
            if (!supported(t, lakes, roof)) {
                throw std::runtime_error("No buildable landing for surveyed gable");
            }
        }
        rows.push_back(roof);
        ++counts[unsigned(use)];
        double theta = roof.turn * pi / 32768;
        maxShift = std::max(maxShift, std::hypot(roof.east / 64. - x, roof.north / 64. - y));
        maxExtent = std::max(
            {maxExtent, std::abs(roof.length * .25 - length), std::abs(roof.width * .25 - width)});
        maxHeight = std::max(maxHeight, std::abs((roof.eave + roof.rise) / 16. - peak));
        maxYaw = std::max(maxYaw, std::abs(std::remainder(theta - angle, 2 * pi)));
        out << roof.east / 64. << '\t' << roof.north / 64. << '\t' << theta << '\t'
            << roof.length * .25 << '\t' << roof.width * .25 << '\t' << roof.eave / 16. << '\t'
            << (roof.eave + roof.rise) / 16. << '\t' << type << '\n';
    }
    out.close();
    if (!in.eof() || rows.empty() || !out) {
        throw std::runtime_error("Roof input or output error");
    }
    Header h{};
    h.region = unsigned(Region::olden);
    h.count = uint32_t(rows.size());
    std::ofstream binary(dest, std::ios::binary);
    binary.write(reinterpret_cast<const char *>(&h), sizeof h);
    binary.write(reinterpret_cast<const char *>(rows.data()), rows.size() * sizeof(Roof));
    binary.close();
    if (!binary) {
        throw std::runtime_error("Asset output failed");
    }
    printf("%u roofs, %zu bytes. Homes %d, barns %d, cabins %d, stores %d, boathouses %d\n",
           h.count, sizeof h + rows.size() * sizeof(Roof), counts[0], counts[1], counts[2],
           counts[3], counts[4]);
    printf("Peak quantization error position %.4f m, dimensions %.4f m, ridge %.4f m, heading %.5f "
           "degrees\n",
           maxShift, maxExtent, maxHeight, deg(maxYaw));
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 4) {
        throw std::runtime_error("villages-pack ROOFS.tsv OUTPUT.efb DECODED.tsv");
    }
    packRoofs(argv[1], argv[2], argv[3]);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
