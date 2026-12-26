#include "camera.hpp"
#include <cstdio>
using namespace fly;

int main() {
    double worst = 0, angleError = 0;
    for (int h = -180; h <= 180; h += 37) {
        for (int p = -90; p <= 90; p += 15) {
            for (int b = -180; b <= 180; b += 30) {
                for (double aspect : {0.5, 1.0, 16.0 / 9, 32.0 / 9}) {
                    Camera cam{{489412.15, -487222.3, 315.2},
                               orientation(rad(h), rad(p), rad(b)),
                               rad(78)};
                    Lens lens = cam.lens(aspect);
                    Camera reflected = reflectionOf(cam);
                    Lens mirror = reflected.lens(aspect);
                    if (dot(cross(reflected.axes.right, reflected.axes.forward),
                            reflected.axes.up) < 1. - 1.e-12) {
                        return 6;
                    }
                    if (dot(cross(cam.axes.right, cam.axes.forward), cam.axes.up) < 1 - 1e-12) {
                        return 1;
                    }
                    for (double u : {-1., -0.31, 0., 0.9, 1.}) {
                        for (double v : {-1., 0., 1.}) {
                            V3 ray = lens.ray(u, v);
                            V3 bounce = mirror.ray(u / 1.12, -v / 1.12);
                            if (length(bounce - V3{ray.x, ray.y, -ray.z}) > 2.e-7) {
                                return 7;
                            }
                            V3 expected = unit(cam.axes.world(
                                {u * aspect * std::tan(rad(39)), 1, -v * std::tan(rad(39))}));
                            angleError = std::max(angleError, length(ray - expected));
                            double previous = 2.;
                            for (double d : {.101, 1., 10., 100., 1e3, 1e4, 1e5, 1e6}) {
                                Point target = cam.eye + ray * (d / dot(cam.axes.forward, ray));
                                V3 ndc = lens.project(pack(target - cam.eye).xyz());
                                if (!(0 < ndc.z && ndc.z < previous)) {
                                    return 2;
                                }
                                previous = ndc.z;
                                worst = std::max(worst, std::max(std::abs(ndc.x - u) * aspect,
                                                                 std::abs(ndc.y - v)) *
                                                            1080);
                            }
                        }
                    }
                }
            }
        }
    }
    // A millimetre displacement at 489 km should survive its trip to a shader.
    Point eye{489000, -210000, 11};
    if (std::abs(pack((eye + east * 1e-3) - eye).x - 1e-3) > 1e-9) {
        return 3;
    }
    auto straight = Camera{}.lens(1);
    auto inverted = Camera{{}, orientation(0, 0, pi)}.lens(1);
    if (straight.ray(1, -1).z <= 0 || inverted.ray(1, -1).z >= 0) {
        return 4;
    }
    printf("Worst round-trip %.6f px at 2160 lines, direction vector error %.3g\n", worst,
           angleError);
    return worst < .005 && angleError < 2e-7 ? 0 : 5;
}
