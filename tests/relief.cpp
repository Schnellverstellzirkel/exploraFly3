#include "relief.hpp"
#include <cstdio>
#include <stdexcept>
using namespace fly;

int main() try {
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.width = field.height = gridSide;
    field.origin = {-regionWidth / 2, -regionWidth / 2, 0};
    field.values.resize(gridArea);
    for (int y = 0; y < gridSide; y++) {
        for (int x = 0; x < gridSide; x++) {
            field.values[y * gridSide + x] =
                uint16_t(16 * (1024 + 128) + x - gridSide / 2 - 2 * (y - gridSide / 2));
        }
    }
    Relief relief;
    relief.create(gpu, field);
    constexpr VkExtent2D dims{721, 413};
    Image depth;
    depth.create(gpu, dims, VK_FORMAT_D32_SFLOAT,
                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Buffer copy;
    copy.create(gpu, dims.width * dims.height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    int covered = 0, holes = 0;
    double worst = 0;
    for (int k = 0; k < 8; k++) {
        Camera camera{{625. * k - 1345.623, -1600. + k * 283.32, 1190. + k * 94},
                      orientation(k * .94, -.44 - .12 * k, .24 * k)};
        auto lens = camera.lens(double(dims.width) / dims.height);
        auto cmd = gpu.begin();
        relief.draw(cmd, k % 2, field, depth, camera, 96 + 17 * k);
        depth.readback(cmd, copy);
        gpu.finish(cmd);
        auto values = static_cast<float *>(copy.ptr);
        for (unsigned j = 0; j < dims.height; j++) {
            for (unsigned i = 0; i < dims.width; i++) {
                auto ray =
                    lens.ray(2. * (i + .5) / dims.width - 1, 2. * (j + .5) / dims.height - 1);
                // Intersect a tilted reference field bent around the same sphere.
                // sqrt(R^2-d^2 |ray.xy|^2) = R + eyeHeight + d * inclination
                constexpr double radius = 6371000.;
                double eyeHeight = camera.eye.z - field.ground(camera.eye);
                double inclination = ray.z - (ray.x - 2 * ray.y) / 160.;
                double b = (radius + eyeHeight) * inclination;
                double c = eyeHeight * (2 * radius + eyeHeight);
                double det =
                    b * b - (inclination * inclination + ray.x * ray.x + ray.y * ray.y) * c;
                if (det < 0 || b >= 0) {
                    continue;
                }
                double distance = c / (-b + std::sqrt(det));
                Point p = camera.eye + ray * distance;
                if (distance <= 0 || std::abs(p.x) > 20400 || std::abs(p.y) > 20400) {
                    continue;
                }
                double z = values[j * dims.width + i];
                covered++;
                if (!(z > 0 && z <= 1)) {
                    holes++;
                    continue;
                }
                double viewDepth = dot(ray, lens.forward.xyz()) * distance;
                worst = std::max(worst, std::abs(lens.forward.w / z - viewDepth) / viewDepth);
            }
        }
    }
    printf("Inclined plane · %d/%d missing · peak relative depth error %.7g\n", holes, covered,
           worst);
    return holes == 0 && covered > 1000000 && worst < .002 ? 0 : 1;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
