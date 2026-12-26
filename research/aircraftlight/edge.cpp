#include "views.hpp"
#include <charconv>

// Measure the port rail's shadow on the clear metal between the decal and
// the panel seam. Subpixel threshold crossings avoid rounding the edge
// height to a whole row. The inspection window is confined to this lab.
namespace {
void measure(const Buffer &copy, VkExtent2D size) {
    auto pixels = static_cast<const uint8_t *>(copy.ptr);
    int s = size.width / 260;
    std::vector<double> height;
    double sum = 0., width = 0.;
    for (int x = 98 * s; x < 207 * s; ++x) {
        auto green = [&](int y) { return double(pixels[4 * (y * size.width + x) + 1]); };
        double shadow = green(46 * s), lit = green(65 * s);
        if (lit <= shadow) {
            puts(" no continuous dark-to-light crossing in the measurement window");
            return;
        }
        auto crossing = [&](double t) {
            double threshold = std::lerp(shadow, lit, t);
            for (int y = 65 * s; y > 46 * s; --y) {
                if (green(y) >= threshold && green(y - 1) < threshold) {
                    return y - (green(y) - threshold) / (green(y) - green(y - 1));
                }
            }
            throw std::runtime_error("Expected a shadow boundary");
        };
        height.push_back(crossing(.5));
        sum += height.back();
        width += crossing(.8) - crossing(.2);
    }
    int radius = 12 * s;
    double residual = 0.;
    for (int i = radius; i < int(height.size()) - radius; ++i) {
        double local = 0.;
        for (int j = -radius; j <= radius; ++j) {
            local += height[i + j];
        }
        double d = height[i] - local / (2 * radius + 1);
        residual += d * d;
    }
    printf(" midpoint %.3f px jitter %.3f px width %.3f px\n", sum / height.size(),
           std::sqrt(residual / (height.size() - 2 * radius)), width / height.size());
}

int number(std::string_view text) {
    int value{};
    auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
        throw std::runtime_error("Expected integer argument");
    }
    return value;
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2 || (argc >= 4 && argc % 2 == 0)) {
        throw std::runtime_error("aircraftlight-edge outputPrefix [scale [sunYaw sunPitch]...]");
    }
    int requested = argc > 2 ? number(argv[2]) : 1;
    if (requested < 1 || requested > 16) {
        throw std::runtime_error("Expected scale between 1 and 16");
    }
    uint32_t scale = requested;
    VkExtent2D size{260 * scale, 84 * scale};
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto render = [&](int yaw, int elevation) {
        auto scene = setup({"edge",
                            {-.464, -.737, 1.095},
                            99.5,
                            11.,
                            5.57,
                            3.8,
                            116. + yaw,
                            double(elevation),
                            0,
                            false});
        scene.temporal = false;
        scene.weather.cover = 0.;
        auto cmd = gpu.begin();
        renderer.record(cmd, 0, field, scene);
        renderer.final.readback(cmd, copy);
        gpu.finish(cmd);
        auto path =
            std::string(argv[1]) + std::to_string(yaw) + "-" + std::to_string(elevation) + ".png";
        savePng(path.c_str(), size, copy);
        printf("%d %d", yaw, elevation);
        measure(copy, size);
    };
    if (argc > 4) {
        for (int i = 3; i < argc; i += 2) {
            render(number(argv[i]), number(argv[i + 1]));
        }
    } else {
        render(-22, 31);
        render(-25, 38);
        render(-72, 52);
        render(-114, 48);
    }
    puts("Terrain adapted from © Kartverket (CC BY 4.0)");
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
