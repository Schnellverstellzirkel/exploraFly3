// Sample the rendered depth in the same angular order as an unregistered
// TLS sweep. Use terrain, earthworks and lake data from the in-game path.
#include "relief.hpp"
#include "png.hpp"
#include "buffer_dependency.hpp"
#include "resident_lakes.hpp"
#include "frames.hpp"
#include "contact.lakes.hpp"
#include "survey.hpp"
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

void scan(const Gpu &gpu, std::ofstream &out, const char *map, const char *prefix) {
    constexpr VkExtent2D extent{1536, 1536};
    constexpr double distance = 280., width = 164.;
    Terrain field;
    field.load({&map, 1}, 1);
    Image mask;
    std::vector<Lake> lakes;
    ContactLakes guard;
    uploadLakes(gpu, mask, lakes, field, &guard);
    Survey cover;
    cover.read(field);
    Relief relief;
    relief.create(gpu, field, &mask, &cover, &guard);
    Image depth;
    depth.create(gpu, extent, VK_FORMAT_D32_SFLOAT,
                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                     VK_IMAGE_USAGE_SAMPLED_BIT);
    Image clay;
    Pass check;
    if (prefix) {
        clay.create(gpu, extent, VK_FORMAT_R8G8B8A8_UNORM,
                    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        check.compute(gpu, "outcrop-check.comp", {texture(depth, gpu.nearest), output(clay)},
                      sizeof(Lens));
    }
    Buffer copy;
    constexpr size_t pixels = size_t(extent.width) * extent.height;
    copy.create(gpu, pixels * sizeof(float), VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Frame frame;
    frame.create(gpu, 0);
    for (size_t i = 0; i < std::size(sites); ++i) {
        const auto &[path, x, y, a, b] = sites[i];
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
        VkCommandBuffer cmd{};
        int patches = 0;
        auto requested = std::getenv("SCAN_SAMPLES");
        int samples = requested ? std::clamp(std::atoi(requested), 1, 4096) : 1;
        std::vector<double> timings;
        for (int j = samples > 1 ? -8 : 0; j < samples; ++j) {
            cmd = frame.begin();
            patches = relief.draw(cmd, 0, field, depth, eye, viewDensity(eye, extent.height, 168.));
            frame.mark("terrain");
            if (j == samples - 1) {
                depth.readback(cmd, copy);
            }
            frame.submit();
            frame.wait();
            if (j >= 0) {
                timings.push_back(frame.report.ms[0]);
            }
        }
        std::sort(timings.begin(), timings.end());

        out << extent.width << ' ' << extent.height << ' ' << distance / width * extent.height
            << ' ' << eye.nearPlane << ' ' << distance << '\n';
        out.write(static_cast<const char *>(copy.ptr), std::streamsize(pixels * sizeof(float)));
        printf("%s (%g,%g) %.1f m, %d patches, %.3f ms\n", path, x, y, z, patches,
               timings[samples / 2]);
        if (relief.outcrop.stream.handle) {
            const auto &stream = relief.outcrop.stream;
            auto packet = gpu.begin();
            bufferDependency(packet, stream, 0, 144, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                             VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
                             VK_ACCESS_2_TRANSFER_READ_BIT);
            VkBufferCopy front{0, 0, 144};
            vkCmdCopyBuffer(packet, stream.handle, copy.handle, 1, &front);
            gpu.finish(packet);
            auto words = static_cast<const uint32_t *>(copy.ptr);
            unsigned budget = 0;
            printf("strips");
            for (int j = 0; j < 6; ++j) {
                printf(" %u", words[5 * j + 1]);
                budget += words[j * 5 + 1] * (words[j * 5] / 3);
            }
            printf(" = %u triangles, links %u, fallback %u\n", budget, words[35], words[31]);
        }
        if (prefix) {
            cmd = frame.begin();
            depth.transition(cmd, sampled);
            clay.transition(cmd, storeOnly);
            auto view = eye.lens(1.);
            check.bind(cmd, 0, &view);
            vkCmdDispatch(cmd, extent.width / 8, extent.height / 8, 1);
            clay.readback(cmd, copy);
            frame.submit();
            frame.wait();
            savePng((std::string(prefix) + std::to_string(i) + ".png").c_str(), extent, copy);
        }
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 2 && argc != 3) {
        throw std::invalid_argument("outcrop-scan output.d32 [prefix]");
    }
    std::ofstream out;
    out.exceptions(std::ios::failbit | std::ios::badbit);
    out.open(argv[1], std::ios::binary);
    out.precision(13);
    Gpu gpu;
    gpu.open();
    scan(gpu, out, olden, argv[2]);
    scan(gpu, out, fjord, argv[2]);
    out.close();
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
