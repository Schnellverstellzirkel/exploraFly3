#include "sampling.hpp"
#include "views.hpp"
#include <cstdio>
using namespace fly;
using namespace farm::reference;

int main(int argc, char **argv) try {
    auto atlas = read(argc > 1 ? argv[1] : "assets/olden.plots.v2.zst");
    auto view = fly::reference("olden");
    const auto &camera = view.scene.camera;
    auto lens = camera.lens(double(view.extent.width) / view.extent.height);
    Terrain ground;
    ground.load({&view.map, 1}, 1);
    auto inspect = [&](int left, int top, int w, int h) {
        Quad stats{};
        int n = 0;
        for (int y = top; y < top + h; ++y) {
            for (int x = left; x < left + w; ++x) {
                auto ray = lens.ray((2. * x + 1.) / view.extent.width - 1.,
                                    (2. * y + 1.) / view.extent.height - 1.);
                double t = -camera.eye.z / ray.z;
                for (int k = 0; k < 8; ++k) {
                    auto hit = camera.eye + t * ray;
                    double z = ground.elevation(hit.x, hit.y);
                    double drop = t * t * (1 - ray.z * ray.z) / (2. * 6371000.);
                    t = (z - drop - camera.eye.z) / ray.z;
                }
                auto p = camera.eye + t * ray;
                auto normal = unit(zenith - ground.gradient(p.x, p.y));
                double cosine = std::max(.18, dot(normal, -ray));
                double mpp = t * 2. * lens.up.w / view.extent.height / std::sqrt(cosine);
                auto plot = sample(*atlas, p.x - 2800, p.y - 1000, mpp, projectedScale(cosine));
                for (int c = 0; c < 4; c++) {
                    stats[c] += plot[c];
                }
                ++n;
            }
        }
        printf("x%d y%d %dx%d %.1f%% managed grass, unassociated linear RGB %.5f %.5f %.5f\n", left,
               top, w, h, 100 * stats[3] / n, stats[0] / stats[3], stats[1] / stats[3],
               stats[2] / stats[3]);
    };
    inspect(168, 583, 300, 188);
    inspect(323, 682, 55, 30);
    inspect(296, 624, 34, 15);
    inspect(371, 625, 35, 32);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
