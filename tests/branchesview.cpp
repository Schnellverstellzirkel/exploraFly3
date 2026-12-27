#include "branchesflux.hpp"
#include "branches.hpp"
#include "pass.hpp"
#include "png.hpp"
#include "space.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>

using namespace fly;
using namespace fly::branches;

namespace {
constexpr VkFormat fmt = VK_FORMAT_R8G8B8A8_UNORM;
constexpr float r[] = {2.35f, 2.45f, 2.8f};
constexpr int columns = variants, rows = speciesCount;
using Clock = std::chrono::steady_clock;

struct Tree {
    F4 base;
    F4 shape;
};

struct View {
    F4 right, up, forward, eye, sun;
};

struct Preview {
    Gpu gpu;
    Buffer model, instances, rgba;
    Image atlas, color, depth;
    Pass pass;
    VkExtent2D extent;
    VkDeviceSize offset;
    const Library &lib;

    explicit Preview(const Library &data, VkExtent2D size) : extent(size), lib(data) {
        gpu.open();
        offset = data.vertices.size() * sizeof(Vertex);
        model.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                     data.vertices.data(), offset, data.indices.data(), 2 * data.indices.size());
        instances.create(gpu, 4096 * sizeof(Tree), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
        atlas.upload(gpu, {data.width, data.width}, fmt, data.atlas.data(), data.atlas.size(),
                     data.mips);
        color.create(gpu, size, fmt,
                     VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        depth.create(gpu, size, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
        rgba.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        Binding vertices = storage(model);
        vertices.buffer.range = offset;
        pass.graphics(gpu, "preview.vert", "preview.frag",
                      {fmt, VK_FORMAT_D32_SFLOAT, VK_CULL_MODE_NONE},
                      {vertices, storage(instances), texture(atlas, gpu.linear)}, sizeof(View));
    }

    void begin(VkCommandBuffer cmd) {
        beginDrawing(cmd, &color, &depth, true);
        VkClearAttachment bg{VK_IMAGE_ASPECT_COLOR_BIT, 0, {.color = {{.845f, .884f, .93f, 1.f}}}};
        VkClearRect rect{{{}, extent}, 0, 1};
        vkCmdClearAttachments(cmd, 1, &bg, 1, &rect);
        vkCmdBindIndexBuffer(cmd, model.handle, offset, VK_INDEX_TYPE_UINT16);
    }

    void save(VkCommandBuffer cmd, const std::string &name) {
        vkCmdEndRendering(cmd);
        color.readback(cmd, rgba);
        gpu.finish(cmd);
        if (!name.empty()) {
            savePng(name.c_str(), extent, rgba);
        }
    }

    std::array<int, rows * columns> survey(int lod, double azimuth, double pitch, double focus,
                                           double height, const std::string &name, double dx = 0.,
                                           double dy = 0., float treeHeight = 16.f,
                                           float uniformRadius = 0.f) {
        auto axes = orientation(rad(azimuth), rad(pitch));
        auto sun = orientation(rad(133), rad(35)).forward;
        uint32_t width = extent.width / columns, tileHeight = extent.height / rows;
        View view{pack(axes.right, height * width * .5 / tileHeight), pack(axes.up, height * .5),
                  pack(axes.forward),
                  pack(zenith * focus + (axes.right * dx + axes.up * dy) * (height / tileHeight)),
                  pack(sun)};
        auto cmd = gpu.begin();
        begin(cmd);
        pass.bind(cmd, 0, &view);
        auto *trees = static_cast<Tree *>(instances.ptr);
        for (int s = 0; s < rows; ++s) {
            for (int k = 0; k < columns; ++k) {
                int i = s * columns + k;
                trees[i] = {{0, 0, 0, treeHeight},
                            {1, 0, uniformRadius > 0.f ? uniformRadius : r[s], float(s)}};
                VkViewport vp{
                    float(k * width), float(s * tileHeight), float(width), float(tileHeight), 0, 1};
                VkRect2D rect{{int(k * width), int(s * tileHeight)}, {width, tileHeight}};
                vkCmdSetViewport(cmd, 0, 1, &vp);
                vkCmdSetScissor(cmd, 0, 1, &rect);
                auto d = lib.draw[s][k][lod];
                vkCmdDrawIndexed(cmd, d.indexCount, 1, d.firstIndex, int(d.firstVertex), i);
            }
        }
        save(cmd, name);
        auto *pixels = static_cast<uint32_t *>(rgba.ptr);
        std::array<int, rows * columns> visible{};
        for (uint32_t j = 0; j < extent.height; ++j) {
            for (uint32_t i = 0; i < extent.width; ++i) {
                if (pixels[j * extent.width + i] != pixels[0]) {
                    ++visible[(j / tileHeight) * columns + i / width];
                }
            }
        }
        return visible;
    }

    void stats() {
        for (double pitch : {0., -45., -90.}) {
            double total[rows][levels]{}, worst[levels]{};
            double energy[rows][levels]{}, masks[rows][levels]{}, mismatch[rows][levels]{};
            std::vector<uint8_t> reference(extent.width * extent.height);
            double h = pitch == -90 ? 8. : 17.5;
            for (int angle = 0; angle < 180; angle += 30) {
                std::array<int, rows * columns> base{};
                for (int lod = 0; lod < levels; ++lod) {
                    auto result = survey(lod, angle, pitch, 8., h, "");
                    if (!lod) {
                        base = result;
                    }
                    auto *pixels = static_cast<uint32_t *>(rgba.ptr);
                    for (uint32_t y = 0; y < extent.height; ++y) {
                        auto species = y * rows / extent.height;
                        for (uint32_t x = 0; x < extent.width; ++x) {
                            auto i = y * extent.width + x;
                            auto p = pixels[i];
                            bool on = p != pixels[0];
                            if (!lod) {
                                reference[i] = on;
                            }
                            mismatch[species][lod] += on != bool(reference[i]);
                            if (!on) {
                                continue;
                            }
                            double red = p & 255u, g = (p >> 8) & 255u, b = (p >> 16) & 255u;
                            masks[species][lod]++;
                            energy[species][lod] +=
                                .2126 * red * red + .7152 * g * g + .0722 * b * b;
                        }
                    }
                    for (int s = 0; s < rows; ++s) {
                        for (int k = 0; k < columns; ++k) {
                            int i = s * columns + k;
                            if (!result[i]) {
                                throw std::runtime_error("Missing crown pixels");
                            }
                            double f = result[i] / double(base[i]);
                            total[s][lod] +=
                                result[i] * std::pow(h * rows / extent.height, 2) / (6 * columns);
                            worst[lod] = std::max(worst[lod], std::abs(1. - f));
                        }
                    }
                }
            }
            printf("elevation %.0f deg, projected area m2\n", -pitch);
            for (int s = 0; s < rows; ++s) {
                double y0 = energy[s][0] / masks[s][0];
                for (int lod = 1; lod < levels; ++lod) {
                    double y = energy[s][lod] / masks[s][lod] / y0;
                    double a = total[s][lod] / total[s][0];
                    if (!(std::abs(y - 1.) < .13 && std::abs(a - 1.) < .13)) {
                        throw std::runtime_error("Excessive change in mean radiance or area");
                    }
                }
                printf("s%d %.3f %.3f %.3f, area ratio %.3f %.3f, radiance ratio %.3f %.3f, mask "
                       "IoU %.3f %.3f\n",
                       s, total[s][0], total[s][1], total[s][2], total[s][1] / total[s][0],
                       total[s][2] / total[s][0], energy[s][1] / masks[s][1] / y0,
                       energy[s][2] / masks[s][2] / y0,
                       1. - 2. * mismatch[s][1] / (masks[s][0] + masks[s][1] + mismatch[s][1]),
                       1. - 2. * mismatch[s][2] / (masks[s][0] + masks[s][2] + mismatch[s][2]));
            }
            printf("max individual area change %.3f %.3f\n", worst[1], worst[2]);
            if (worst[1] > .15 || worst[2] > .23) {
                throw std::runtime_error("Unstable LOD silhouette");
            }
        }
    }

    void beamTest() {
        test::BeamTest test(lib);
        double squared = 0., worst = 0.;
        int count = 0;
        for (double pitch : {0., -15., -30., -45., -60., -75., -90.}) {
            double h = pitch == -90 ? 8. : 17.5;
            V3 integrated[rows]{};
            double projected[rows]{};
            constexpr int samples = 6;
            for (int i = 0; i < samples; ++i) {
                double angle = 360. * i / samples + 7.;
                auto sun = -orientation(rad(angle), rad(pitch)).forward;
                auto image = survey(0, angle, pitch, 8., h, "");
                for (int s = 0; s < rows; ++s) {
                    for (int k = 0; k < columns; ++k) {
                        integrated[s] += test.area(lib.draw[s][k][0], sun, r[s], 16.);
                        projected[s] +=
                            image[s * columns + k] * std::pow(h * rows / extent.height, 2);
                    }
                }
            }
            printf("sun %3.0f deg, transmission predicted / observed / relative energy\n", -pitch);
            for (int s = 0; s < rows; ++s) {
                auto p = integrated[s];
                double error = p.x / projected[s] - 1.;
                squared += error * error;
                worst = std::max(worst, std::abs(error));
                ++count;
                printf(" s%d %.3f %.3f %.3f, m2 actual %.2f total %.2f foliage %.2f\n", s,
                       p.x / p.y, projected[s] / p.y, p.x / projected[s],
                       projected[s] / (samples * columns), p.y / (samples * columns),
                       p.z / (samples * columns));
            }
        }
        double rms = std::sqrt(squared / count);
        printf("relative RMS %.4f worst %.4f\n", rms, worst);
        if (!(rms < .06 && worst < .12)) {
            throw std::runtime_error("Unbalanced direct visibility");
        }
    }

    void shortTrees() {
        // Hold out short tree proportions and change every direction.
        // For q=Ap a world-space ray L maps to normalize(inverse(A)L).
        constexpr double h = 7.33, radius = 2.03, size = 10.4;
        test::BeamTest test(lib);
        double rms = 0., rmsBefore = 0.;
        int count = 0;
        for (double pitch : {-6., -23., -38., -54., -68., -83.}) {
            double before[rows]{}, after[rows]{}, actual[rows]{};
            for (int i = 0; i < 5; ++i) {
                double angle = 72. * i + 31.;
                auto sun = -orientation(rad(angle), rad(pitch)).forward;
                auto image = survey(0, angle, pitch, h * .5, size, "", 0., 0., h, radius);
                for (int s = 0; s < rows; ++s) {
                    for (int k = 0; k < columns; ++k) {
                        auto d = lib.draw[s][k][0];
                        before[s] += test.area(d, sun, radius, h).x;
                        after[s] += test.area(d, sun, radius, h, 16. * radius / (h * r[s])).x;
                        actual[s] +=
                            image[s * columns + k] * std::pow(size * rows / extent.height, 2);
                    }
                }
            }
            printf("sun %2.0f deg, predicted / actual with world, model sun direction", -pitch);
            for (int s = 0; s < rows; ++s) {
                double ratio = after[s] / actual[s], base = before[s] / actual[s];
                rms += (ratio - 1.) * (ratio - 1.);
                rmsBefore += (base - 1.) * (base - 1.);
                ++count;
                printf(" s%d %.3f %.3f", s, base, ratio);
            }
            printf("\n");
        }
        printf("short tree relative RMS %.3f vs %.3f\n", std::sqrt(rmsBefore / count),
               std::sqrt(rms / count));
        if (!(rms < rmsBefore && std::sqrt(rms / count) < .07)) {
            throw std::runtime_error("Unexpected beam energy on short trees");
        }
    }

    void motion() {
        for (int lod = 0; lod < levels; ++lod) {
            double rms = 0., worst = 0.;
            for (double angle : {0., 35., 70.}) {
                double avg[rows * columns]{}, avg2[rows * columns]{};
                constexpr int n = 17;
                for (int i = 0; i < n; ++i) {
                    double f = i / double(n);
                    auto match =
                        survey(lod, angle, -28., 8., lod == 2 ? 31. : 17.5, "", f, .87 * f);
                    for (int j = 0; j < rows * columns; ++j) {
                        double area = match[j];
                        avg[j] += area / n;
                        avg2[j] += area * area / n;
                    }
                }
                for (int j = 0; j < rows * columns; ++j) {
                    if (avg[j] == 0.) {
                        throw std::runtime_error("Missing projected area");
                    }
                    double var = std::max(0., avg2[j] / (avg[j] * avg[j]) - 1.);
                    rms += var;
                    worst = std::max(worst, std::sqrt(var));
                }
            }
            printf("lod%d subpixel area CV rms %.3f%% worst %.3f%%\n", lod,
                   100. * std::sqrt(rms / (3 * rows * columns)), 100. * worst);
            if (worst > .05) {
                throw std::runtime_error("Subpixel instability");
            }
        }
    }

    void bench(int repeats, double height, double pitch, const std::string &name,
               double spacing = 5., double averageHeight = 16., bool adaptive = false) {
        auto axes = orientation(0, rad(pitch));
        double ty = std::tan(rad(29.)), tx = ty * extent.width / extent.height;
        View view{pack(axes.right, tx), pack(axes.up, ty), pack(axes.forward),
                  pack(zenith * height, 1.), pack(orientation(rad(133), rad(35)).forward)};

        struct Batch {
            Draw d;
            int first{}, count{};
        };

        std::array<Batch, rows * columns * levels> batches{};
        std::vector<std::pair<int, Tree>> trees;
        uint32_t seed = 48499;
        auto jitter = [&]() {
            seed = 1664525u * seed + 1013904223u;
            return (double(seed >> 8) / 16777216.) - .5;
        };
        int reach = int(std::ceil(140. / spacing));
        for (int x = -reach; x <= reach; ++x) {
            for (int y = -reach; y <= reach; ++y) {
                double h = averageHeight * (1. + .4375 * jitter()),
                       scale = (averageHeight < 10. ? .87 : 1.) + .26 * jitter();
                V3 base{spacing * (x + .62 * jitter()), spacing * (y + .62 * jitter()), 0.};
                auto d = axes.local(base + zenith * (.6 * h - height));
                double dist2 = norm2(d);
                if (dist2 > 140. * 140. || std::abs(d.x) > d.y * tx + 5. ||
                    std::abs(d.z) > d.y * ty + 10.) {
                    continue;
                }
                int k = int(variants * (jitter() + .5)), s = int(rows * (jitter() + .5));
                double area = adaptive ? h * scale / 16. : 1.;
                int lod = dist2 < 40. * 40. * area ? 0 : dist2 < 90. * 90. * area ? 1 : 2;
                auto id = (lod * rows + s) * columns + k;
                batches[id].d = lib.draw[s][k][lod];
                double yaw = jitter() * 2. * pi;
                Tree tree{
                    pack(base, h),
                    {float(std::cos(yaw)), float(std::sin(yaw)), float(r[s] * scale), float(s)}};
                trees.emplace_back(id, tree);
            }
        }
        if (trees.size() * sizeof(Tree) > instances.size) {
            throw std::runtime_error("Too many tree instances for test buffer");
        }
        std::sort(trees.begin(), trees.end(), [](auto &a, auto &b) { return a.first < b.first; });
        for (size_t i = 0; i < trees.size(); ++i) {
            auto &b = batches[trees[i].first];
            if (!b.count) {
                b.first = int(i);
            }
            ++b.count;
            static_cast<Tree *>(instances.ptr)[i] = trees[i].second;
        }
        auto submit = [&](VkCommandBuffer cmd) {
            begin(cmd);
            pass.bind(cmd, 0, &view);
            for (auto &b : batches) {
                if (b.count) {
                    vkCmdDrawIndexed(cmd, b.d.indexCount, b.count, b.d.firstIndex,
                                     int(b.d.firstVertex), b.first);
                }
            }
        };
        auto capture = gpu.begin();
        submit(capture);
        save(capture, name);
        printf("%.0f stems/ha, %.1f m mean height, %s LOD\n", 10000. / (spacing * spacing),
               averageHeight, adaptive ? "projected area" : "distance");
        for (int lod = 0; lod < levels; ++lod) {
            uint64_t tris = 0, verts = 0;
            int count = 0;
            for (int i = 0; i < rows * columns; ++i) {
                auto &b = batches[lod * columns * rows + i];
                tris += uint64_t(b.count) * b.d.indexCount / 3;
                if (b.count) {
                    auto first = lib.indices.begin() + b.d.firstIndex;
                    verts +=
                        uint64_t(b.count) * (1 + *std::max_element(first, first + b.d.indexCount));
                }
                count += b.count;
            }
            printf("LOD %d %d trees %lu triangles %lu vertices\n", lod, count, tris, verts);
        }
        if (!repeats) {
            return;
        }
        VkQueryPool query{};
        VkQueryPoolCreateInfo info{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        info.queryType = VK_QUERY_TYPE_TIMESTAMP;
        info.queryCount = 2 * repeats;
        VK_TRY(vkCreateQueryPool(gpu.device, &info, nullptr, &query));
        auto cmd = gpu.begin();
        for (int i = 0; i < 8; ++i) {
            submit(cmd);
            vkCmdEndRendering(cmd);
        }
        vkCmdResetQueryPool(cmd, query, 0, info.queryCount);
        for (int i = 0; i < repeats; ++i) {
            vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, query, 2 * i);
            submit(cmd);
            vkCmdEndRendering(cmd);
            vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, query, 2 * i + 1);
        }
        gpu.finish(cmd);
        std::vector<uint64_t> times(info.queryCount);
        VK_TRY(vkGetQueryPoolResults(gpu.device, query, 0, info.queryCount, times.size() * 8,
                                     times.data(), 8,
                                     VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT));
        vkDestroyQueryPool(gpu.device, query, nullptr);
        std::vector<double> ms;
        for (int i = 0; i < repeats; ++i) {
            ms.push_back((times[2 * i + 1] - times[2 * i]) * gpu.properties.limits.timestampPeriod *
                         1.e-6);
        }
        std::sort(ms.begin(), ms.end());
        printf("GPU %ux%u %d samples %.0fm agl %.1f deg p50 %.4f p95 %.4f p99 %.4f ms\n",
               extent.width, extent.height, repeats, height, pitch, ms[repeats / 2],
               ms[int(.95 * repeats)], ms[int(.99 * repeats)]);
    }
};
} // namespace

int main(int argc, char **argv) try {
    auto start = Clock::now();
    bool hill = argc > 1 && !strcmp(argv[1], "hill-country");
    auto lib = build(hill ? Habitat::hillCountry : Habitat::boreal);
    printf("startup %.2f ms\n",
           std::chrono::duration<double, std::milli>(Clock::now() - start).count());
    std::string path = ".cache/branches/";
    std::string mode = argc > 1 ? argv[1] : "gallery";
    if (hill) {
        Preview p(lib, {1920, 1200});
        for (int lod = 0; lod < levels; ++lod) {
            p.survey(lod, 32., -11., 4., 11.25, path + "hill-" + std::to_string(lod) + ".png", 0.,
                     0., 8.f, 4.35f);
        }
    } else if (mode == "bench") {
        Preview p(lib, {1920, 1080});
        int n = argc > 2 ? std::max(0, atoi(argv[2])) : 0;
        p.bench(n, 27., -18., path + "low.png");
        p.bench(n, 71., -38., path + "high.png");
    } else if (mode == "dense") {
        Preview p(lib, {1920, 1080});
        int n = argc > 2 ? std::max(0, atoi(argv[2])) : 0;
        for (bool adaptive : {false, true}) {
            p.bench(n, 17., -19., path + (adaptive ? "dense-adaptive.png" : "dense.png"),
                    std::sqrt(10000. / 850.), 8.5, adaptive);
            p.bench(n, 17., -19., "", std::sqrt(10000. / 1400.), 6.5, adaptive);
        }
    } else if (mode == "checks") {
        Preview p(lib, {1024, 768});
        p.stats();
        p.beamTest();
        p.shortTrees();
    } else if (mode == "short") {
        Preview p(lib, {1024, 768});
        p.shortTrees();
    } else if (mode == "light") {
        Preview p(lib, {1024, 768});
        p.beamTest();
    } else if (mode == "motion") {
        Preview p(lib, {768, 576});
        p.motion();
    } else if (mode == "stats") {
        Preview p(lib, {1024, 768});
        p.stats();
    } else {
        Preview p(lib, {1200, 1800});
        for (int lod = 0; lod < levels; ++lod) {
            p.survey(lod, 0, 0, 8., 17.25, path + "level" + std::to_string(lod) + ".png");
        }
        p.survey(0, 54., -64., 10.5, 12., path + "upper.png");
        p.survey(0, 41., 8., 12.5, 4.0, path + "details.png");
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "branchesview failed. %s\n", e.what());
    return 2;
}
