#include "../aircraftlight/views.hpp"
#include "glass.hpp"
#include <chrono>
#include <filesystem>

namespace {
void measure() {
    using Clock = std::chrono::steady_clock;
    auto start = Clock::now();
    GlassWear film{0x8a4c02};
    auto ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    printf("generated %zu bytes in %.2f ms\n", film.atlas.size() * sizeof(GlassWear::Ink), ms);
    int w = film.width, h = film.height;
    size_t i = 0;
    for (int lod = 0; lod < film.levels; ++lod) {
        double gain = 1 << std::min(lod, 5);
        double grooves = 0, dust = 0, mean = 0, glints = 0;
        for (int p = 0; p < w * h; ++p) {
            auto a = film.atlas.at(i++);
            double area = a[0] / 2040., u = (a[1] - 128) / 1016., v = (a[2] - 128) / 1016.;
            double len = std::hypot(u, v);
            grooves += area;
            dust += a[3] / 768.;
            mean += area / std::sqrt(79.);
            if (area > 0.) {
                double aligned = std::min(len, area);
                for (int j = 0; j < 64; ++j) {
                    double x = 2 * pi * j / 64;
                    double projection = (u * std::cos(x) + v * std::sin(x)) / std::max(1.e-12, len);
                    glints += (aligned / (1 + 39. * (1 + projection)) +
                               (area - aligned) / std::sqrt(79.)) /
                              64;
                }
            }
        }
        // Sanity check the directional closure against the integral
        // before any solar intensity, BRDF or camera response.
        if (mean <= 0. || std::abs(glints - mean) > mean * .00001) {
            throw std::runtime_error("Directional energy mismatch");
        }
        printf("lod %d scratch %.6f dust %.6f mean glint %.6f\n", lod, grooves / (w * h * gain),
               dust / (w * h * gain), glints / (w * h * gain));
        w = std::max(1, w / 2);
        h = std::max(1, h / 2);
    }
    if (i != film.atlas.size()) {
        throw std::runtime_error("Glass mip size mismatch");
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc == 1) {
        measure();
        return 0;
    }
    if (argc != 2) {
        throw std::runtime_error("glass [output-directory]");
    }
    auto folder = std::filesystem::path(argv[1]);
    std::filesystem::create_directories(folder);
    VkExtent2D size{1920, 1080};
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    const Pose cases[]{{"side", {}, 61., 11., 0, 55., 164., 19., 0, true},
                       {"side-look", {}, 67., 11., 0, 55., 164., 19., 0, true},
                       {"zoom", {}, 61., 11., 0, 18., 164., 19., 0, true},
                       {"front", {}, 0., 2., 0, 62., 130., 21., 0, true},
                       {"backlit", {}, 0., 2., 0, 62., 326., 19., 0, true},
                       {"oblique", {}, 28., 2., 0, 35., 128., 7., 0, true}};
    for (auto &pose : cases) {
        auto scene = setup(pose);
        scene.temporal = false;
        scene.weather.cover = 0.;
        auto cmd = gpu.begin();
        renderer.record(cmd, 0, field, scene);
        renderer.final.readback(cmd, copy);
        gpu.finish(cmd);
        savePng((folder / (std::string(pose.tag) + ".png")).c_str(), size, copy);
    }
    puts("Terrain adapted from © Kartverket (CC BY 4.0)");
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
