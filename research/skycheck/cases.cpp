#include "integrate.hpp"
#include "views.hpp"
#include <cstdio>

using namespace skycheck;
namespace {
void print(V3 v) {
    std::printf("  %6.2f %6.2f %6.2f", v.x * 1000, v.y * 1000, v.z * 1000);
}
} // namespace

int main() {
    auto state = fly::reference("olden").scene;
    auto lens = state.camera.lens(1280. / 786);
    auto sunDir = state.light.sun;
    double h = state.camera.eye.z * .001;
    struct Sample { int x, y; };
    Sample samples[]{{608, 336}, {610, 355}, {641, 375}, {656, 397}, {684, 432}, {693, 490},
                     {641, 568}, {632, 640}};
    V3 baseline[std::size(samples)]{};
    struct Test { const char *name; Profile p; };
    Test tests[]{{"engine", clear}, {"wider phase", aerosol(.005328, 0, 1.2, .90, .60)},
                 {"dry", aerosol(.025, 1.2)}, {"coastal", coastal}, {"summer", aerosol(.085, 1.2)}};
    for (auto [name, p] : tests) {
        Sun solarMap;
        Scatter j;
        setup(solarMap, j, p);
        Approx approx{j};
        std::printf("\n%s · incident irradiance/π × 1000 for normal up\n", name);
        std::printf("h   sun          J source                E_sky/π            ΔEV "
                    "      beam × μ/π\n");
        for (auto z : {0., h, 5., 12.}) {
            for (double elev : {2., 15., 51., 88.}) {
                double mu = std::sin(fly::rad(elev));
                auto spherical = hadamard(j.atHeight(z, mu), tint);
                auto cosine = hadamard(diffuse(p, solarMap, approx, z, mu, 24, 28, 48), tint);
                auto directSun = hadamard(solarMap.atHeight(z, mu), tint) * (mu / pi);
                std::printf("%5.2f %2.0f", z, elev);
                print(spherical);
                print(cosine);
                std::printf(" %+.3f", stop(luma(cosine), luma(spherical)));
                print(directSun);
                puts("");
            }
        }
        std::printf("Olden center flat reflection before Fresnel, RGB radiance × 1000\n"
                    "y   elev  azimuth         camera                 receiver  "
                    "    ΔEVcam   ΔEVtotal    %%J\n");
        int i = 0;
        for (auto [x, y] : samples) {
            V3 ray = lens.ray(2 * (x + .5) / 1280 - 1, 2 * (y + .5) / 786 - 1);
            double c = (dot(sunDir, ray) - sunDir.z * ray.z) /
                       (horizontal(ray.z) * horizontal(sunDir.z));
            auto get = [&](double z) {
                return integrate(p, solarMap, approx, {z, -ray.z, sunDir.z, c}, 1024);
            };
            auto eye = get(h), lake = get(0);
            auto camera = hadamard(tint, eye.total()), receiver = hadamard(tint, lake.total());
            if (p.g == clear.g) baseline[i] = camera;
            std::printf("%d %5.2f   %5.2f ", y, fly::deg(std::asin(-ray.z)), fly::deg(std::acos(c)));
            print(camera);
            print(receiver);
            std::printf("   %+.3f   %+.3f   %4.1f\n", stop(luma(receiver), luma(camera)),
                        stop(luma(receiver), luma(baseline[i])), 100 * luma(lake.multi) / luma(lake.total()));
            ++i;
        }
    }
}
