#include "survey.hpp"
#include "lakes.hpp"
#include <cstdio>
#include <cstdlib>

using namespace fly;

namespace {
struct Choice {
    double score{}, x{}, y{}, h{}, bearing{}, slope{}, snow{}, bare{};

    void show(const char *label) const {
        printf("%s (%6.1f,%6.1f,%7.2f) bearing %6.2f° grade %.2f score %.2f snow %.2f NDVI %.2f\n",
               label, x, y, h, bearing, slope, score, snow, bare);
        for (auto [distance, alt] :
             {std::pair{12., 4.}, std::pair{32., 14.}, std::pair{88., 39.}}) {
            auto a = orientation(rad(bearing));
            printf(" -> %.2f %.2f %.2f %.2f %.1f 0 %.2f 33 55 168\n", x - a.forward.x * distance,
                   y - a.forward.y * distance, h + alt, bearing, -deg(std::atan(alt / distance)),
                   bearing + 125.);
        }
    }
};
} // namespace

int main(int argc, char **argv) {
    const char *file = argc > 1 ? argv[1] : "assets/fjord.efh";
    Terrain f;
    if (std::string_view(file).ends_with("tafjord.efh")) {
        f.loadSurvey(file);
    } else {
        f.load({&file, 1}, 1);
    }
    Survey survey;
    survey.read(f);
    Lakes l;
    l.find(f);
    const auto &s = survey.cells[int(f.regions.at(0, 0))];
    Choice selected[8]{};
    auto h = [&](int i) { return altitude(f.values[i]); };
    for (int y = 850; y < 3290; y += 1) {
        for (int x = 850; x < 3290; x += 1) {
            int i = x + y * gridSide;
            double snow = ((s[i] >> 8) & 15) / 15., ndvi = ((s[i] >> 4) & 15) / 15.;
            if (h(i) < .2 || snow > .4 || ndvi > .8 || (s[i] >> 12) > 3) {
                continue;
            }
            int type = h(i) < 3. ? 0 : l.water[i] > 8 && l.water[i] < 82 ? 1 : h(i) > 1200 ? 2 : 3;
            double deltaX = (h(i + 1) - h(i - 1)) * .05;
            double deltaY = (h(i + gridSide) - h(i - gridSide)) * .05;
            double slope = std::hypot(deltaX, deltaY);
            if (slope < .08 || slope > 1.) {
                continue;
            }
            double px = (x - gridSide / 2) * 10., py = (y - gridSide / 2) * 10.;
            double bearing = deg(std::atan2(deltaX, deltaY));
            if (type >= 2 && std::abs(px + 7150) < 160. && std::abs(py + 5040) < 200.) {
                type = 4;
            }
            if (ndvi > .5) {
                if (h(i) > 1.5 && h(i) < 7.) {
                    type = 5;
                } else if (l.water[i] > 5 && l.water[i] < 64) {
                    type = 6;
                } else if (h(i) > 810. && h(i) < 1100.) {
                    type = 7;
                } else {
                    continue;
                }
                if (slope > .36) {
                    continue;
                }
            }
            double score = 0.;
            auto I = orientation(rad(bearing));
            double supply =
                (f.elevation(px + 105. * I.forward.x, py + 105. * I.forward.y) - h(i)) / 105.;
            double ambient = 0.;
            for (int j = -3; j <= 3; ++j) {
                for (int u = -3; u <= 3; ++u) {
                    int k = i + j * gridSide + u;
                    if (h(k) < .1 || l.water[k] > 100) {
                        continue;
                    }
                    double v = 1. - ((s[k] >> 4) & 15) / 15., a = 1. - ((s[k] >> 8) & 15) / 15.;
                    ambient += v * a;
                    double grade =
                        std::hypot(h(k + 1) - h(k - 1), h(k + gridSide) - h(k - gridSide)) * .05;
                    double land = type == 0   ? double(h(k) < 6.)
                                  : type == 1 ? double(l.water[k] > 0)
                                  : type == 2 ? double(grade < .32)
                                              : double(grade > .53 && grade < .8);
                    if (type >= 5) {
                        v = 1. - v;
                        if (v > .86 || (s[k] >> 12) > 4 || grade > .65) {
                            v = 0.;
                        }
                        land = type == 5   ? double(h(k) > 1.4 && h(k) < 8.)
                               : type == 6 ? double(l.water[k] > 2 && l.water[k] < 77)
                                           : 1.;
                    }
                    score += land * a * v;
                }
            }
            score = score * (type >= 5 ? ndvi : 1. - ndvi) * (1. - snow) + .05 * ambient;
            score *= type >= 3 ? 1. + std::clamp(supply, 0., 1.) : 1.;
            if (score > selected[type].score) {
                selected[type] = {score, px, py, h(i), bearing, slope, snow, ndvi};
            }
        }
    }
    int t = 0;
    for (auto *name : {"shore", "lake", "plateau", "talus", "photo", "bank birch", "lake birch",
                       "alpine birch"}) {
        selected[t++].show(name);
    }
}
