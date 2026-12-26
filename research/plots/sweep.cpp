#include "farming.hpp"
#include <cstdio>
using namespace farm;

int main() try {
    TIFFSetWarningHandler(nullptr);
    Fields field;
    field.connect();
    field.group(.28f, 12);
    std::array<std::vector<Albedo>, 5> model;
    for (int f = 0; f < 5; f++) {
        model[f] = fit(field, f);
    }
    for (double pull : {.015625, .0625, .125, .25, .5}) {
        for (double penalty : {.0025, .005, .01, .02}) {
            for (int radius : {3, 4, 5, 6, 8}) {
                int n = 0;
                double square = 0, lo = 1., hi = 0.;
                for (auto &c : field.cores) {
                    if (!pure(c) || c.group < 0) {
                        continue;
                    }
                    int f = fold(c);
                    if (model[f][c.group].mass < 2.) {
                        continue;
                    }
                    auto p = guided(field, model[f], c, f, 3, radius, penalty, pull).value;
                    lo = std::min({lo, p.x, p.y, p.z});
                    hi = std::max({hi, p.x, p.y, p.z});
                    ++n;
                    square += fly::norm2(p - c.colour);
                }
                printf("%.7f range %.4f..%.4f pull %.6f penalty %.4f radius %d\n",
                       std::sqrt(square / (n * 3)), lo, hi, pull, penalty, radius);
            }
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
