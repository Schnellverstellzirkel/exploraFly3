#include "farming.hpp"
#include <cstdio>

using namespace farm;

int main() try {
    TIFFSetWarningHandler(nullptr);
    Fields field;
    field.connect();
    field.group(.28f, 12);
    source::Canopy canopy;
    auto &h = canopy.ground;
    const Spectrum early(Date::june6, true), mid(Date::july1, true);
    puts("x y face group purity rise gradient_x gradient_y june_r june_g june_b june_nir mid_r "
         "mid_g mid_b mid_nir late_r late_g late_b late_nir");
    for (auto &c : field.cores) {
        if (!pure(c) || c.group < 0) {
            continue;
        }
        int x = c.cell % side * 10 + 5, y = c.cell / side * 10 + 5;
        auto slope = [&](int m, int p) {
            double a = 0;
            for (int j = -5; j < 5; ++j) {
                int k = N * y + x + j * p;
                a += h[k + 10 * m] - h[k - 10 * m];
            }
            return a / 200.;
        };
        printf("%d %d %d %d %.5f %.5f %.7f %.7f", x, y, c.face, c.group, c.purity, c.rise,
               slope(1, N), slope(N, 1));
        for (auto b : {early.at(x, y), mid.at(x, y), c.summer}) {
            printf(" %d %d %d %d", b.red, b.green, b.blue, b.nir);
        }
        puts("");
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
