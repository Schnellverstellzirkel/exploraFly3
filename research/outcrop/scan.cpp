// Sample the rendered depth in the same angular order as an unregistered
// TLS sweep. Use terrain, earthworks and lake data from the in-game path.
#include "relief.hpp"
#include "resident_lakes.hpp"
#include "frames.hpp"
#include <cstdio>
#include <fstream>
#include <stdexcept>

namespace {
using namespace fly;

struct Site {
    const char *map;
    double x, y, azimuth, dip;
};

constexpr const char *olden = "assets/olden.efh", *fjord = "assets/fjord.efh";
// Include the observation sites used for native photo comparisons and
// ridges of different aspects in two independently surveyed catchments.
constexpr Site sites[] = {
    {olden, 3067.5, 3687.5, -16.75, 14.}, {olden, 6155., 392.5, 46.64, 10.},
    {olden, 13420., 2410., 153., 10.},    {olden, 1590., -14540., 118., 11.},
    {olden, -6710., 470., -67., 13.},     {fjord, -3050., 3140., 65., 11.},
    {fjord, -14010., 9600., 80., 12.},    {fjord, 3390., 6250., 165., 13.},
    {fjord, 810., 7750., 26., 14.},       {fjord, -3380., -7520., -13., 15.},
};

void scan(const Gpu &gpu, std::ofstream &out, const char *map) {
    constexpr VkExtent2D extent{1536, 1536};
    constexpr double distance = 280., width = 164.;
    Terrain field;
    field.load({&map, 1}, 1);
    Image mask;
    std::vector<Lake> lakes;
    uploadLakes(gpu, mask, lakes, field);
    Relief relief;
    relief.create(gpu, field, &mask);
    Image depth;
    depth.create(gpu, extent, VK_FORMAT_D32_SFLOAT,
                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Buffer copy;
    constexpr size_t pixels = size_t(extent.width) * extent.height;
    copy.create(gpu, pixels * sizeof(float), VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Frame frame;
    frame.create(gpu, 0);
    for (const auto &[path, x, y, a, b] : sites) {
        if (std::string_view(path) != map) {
            continue;
        }
        auto axes = orientation(rad(a), rad(-b));
        double z = field.elevation(x, y);
        Camera eye{Point{x, y, z} - axes.forward * distance, axes,
                   2. * std::atan(.5 * width / distance)};
        if (field.elevation(eye.eye.x, eye.eye.y) >= eye.eye.z) {
            throw std::runtime_error("Survey station inside terrain");
        }
        auto cmd = frame.begin();
        int patches = relief.draw(cmd, 0, field, depth, eye, viewDensity(eye, extent.height, 168.));
        depth.readback(cmd, copy);
        frame.submit();
        frame.wait();
        out << extent.width << ' ' << extent.height << ' ' << distance / width * extent.height
            << ' ' << eye.nearPlane << ' ' << distance << '\n';
        out.write(static_cast<const char *>(copy.ptr), std::streamsize(pixels * sizeof(float)));
        printf("%s (%g,%g) %.1f m, %d patches\n", path, x, y, z, patches);
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 2) {
        throw std::invalid_argument("outcrop-scan output.d32");
    }
    std::ofstream out;
    out.exceptions(std::ios::failbit | std::ios::badbit);
    out.open(argv[1], std::ios::binary);
    out.precision(13);
    Gpu gpu;
    gpu.open();
    scan(gpu, out, olden);
    scan(gpu, out, fjord);
    out.close();
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
