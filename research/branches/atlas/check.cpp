#include "bough_atlas.hpp"
#include "pass.hpp"
#include "png.hpp"
#include "space.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>
using namespace fly;
using namespace fly::branches;

namespace {
constexpr VkFormat fmt = VK_FORMAT_R8G8B8A8_UNORM;
constexpr float nominal[]{2.35, 2.45, 2.8};
constexpr uint32_t maxTrees = 350000;
std::filesystem::path outputFolder;
using Clock = std::chrono::steady_clock;

struct Tree {
    F4 base, shape;
};

struct View {
    F4 right, up, forward, eye, sun, config;
};

struct Error {
    double ref{}, pred{}, same{}, y0{}, y{}, drift2{}, edge0{}, edge{};
    int count{};

    static double luma(uint32_t p) {
        double r = p & 255, g = (p >> 8) & 255, b = (p >> 16) & 255;
        return (.2126 * r * r + .7152 * g * g + .0722 * b * b) / 65025.;
    }

    void add(const uint32_t *p, const uint32_t *q, int w, int h, int stride, uint32_t blank) {
        int n0 = 0, n1 = 0;
        for (int j = 0; j < h; ++j) {
            for (int i = 0; i < w; ++i) {
                int k = j * stride + i;
                auto a = p[k], b = q[k];
                if (i && j) {
                    for (int step : {1, stride}) {
                        edge0 += (a == blank) != (p[k - step] == blank);
                        edge += (b == blank) != (q[k - step] == blank);
                    }
                }
                if (a != blank) {
                    ++n0;
                    y0 += luma(a);
                }
                if (b != blank) {
                    ++n1;
                    y += luma(b);
                }
                same += a != blank && b != blank;
            }
        }
        ref += n0;
        pred += n1;
        count++;
        if (n0 > 0) {
            drift2 += std::pow(n1 / double(n0) - 1., 2);
        }
    }

    void print() const {
        printf(" area %.3f rms %.3f Y %.3f IoU %.3f edge %.3f", pred / ref,
               std::sqrt(drift2 / count), y * ref / (y0 * pred), same / (ref + pred - same),
               edge / edge0);
    }
};

struct Lab {
    Gpu gpu;
    Buffer model, instances, rgba;
    Image atlas, color, depth;
    BoughAtlas data;
    Pass pass;
    VkExtent2D extent;
    VkDeviceSize first, quad;
    Library &lib;

    Lab(Library &library, VkExtent2D size) : extent(size), lib(library) {
        gpu.open();
        first = lib.vertices.size() * sizeof(Vertex);
        auto &indices = lib.indices;
        quad = first + 2 * indices.size();
        for (uint16_t i : {0, 1, 2, 2, 1, 3}) {
            indices.push_back(i);
        }
        if (indices.size() % 2) {
            indices.push_back(0);
        }
        model.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                     lib.vertices.data(), first, indices.data(), indices.size() * 2);
        atlas.upload(gpu, {lib.width, lib.width}, fmt, lib.atlas.data(), lib.atlas.size(),
                     lib.mips);
        auto t = Clock::now();
        data.create(gpu, lib, model, atlas);
        printf("atlas build wall %.2f ms\n",
               std::chrono::duration<double, std::milli>(Clock::now() - t).count());
        instances.create(gpu, maxTrees * sizeof(Tree), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
        color.create(gpu, size, fmt,
                     VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        depth.create(gpu, size, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
        rgba.create(gpu, 4ull * extent.width * extent.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                    true);
        auto mesh = storage(model);
        mesh.buffer.range = first;
        pass.graphics(gpu, "bough_atlas_preview.vert", "bough_atlas_preview.frag",
                      {fmt, depth.format, VK_CULL_MODE_NONE},
                      {mesh, storage(instances), texture(atlas, gpu.linear),
                       texture(data.surface, gpu.linear), texture(data.detail, gpu.linear)},
                      sizeof(View));
    }

    void start(VkCommandBuffer cmd) {
        beginDrawing(cmd, &color, &depth, true);
        VkClearAttachment bg{VK_IMAGE_ASPECT_COLOR_BIT, 0, {.color = {{.845f, .884f, .93f, 1.f}}}};
        VkClearRect full{{{}, extent}, 0, 1};
        vkCmdClearAttachments(cmd, 1, &bg, 1, &full);
    }

    void save(VkCommandBuffer cmd, std::string name) {
        vkCmdEndRendering(cmd);
        color.readback(cmd, rgba);
        gpu.finish(cmd);
        if (!name.empty()) {
            savePng((outputFolder / name).c_str(), extent, rgba);
        }
    }

    void draw(VkCommandBuffer cmd, int mode, uint32_t n = 1, int tree = 0) {
        vkCmdBindIndexBuffer(cmd, model.handle, mode ? quad : first, VK_INDEX_TYPE_UINT16);
        if (mode) {
            vkCmdDrawIndexed(cmd, 6, n, 0, 0, tree);
        } else {
            auto d = lib.draw[tree / 4][tree % 4][0];
            vkCmdDrawIndexed(cmd, d.indexCount, 1, d.firstIndex, int(d.firstVertex), tree);
        }
    }

    void panel(VkCommandBuffer cmd, int mode, int col, int row, int w, int h, int tree, double yaw,
               double pitch, double height, double pixels, double jitter = 0.) {
        auto axes = orientation(rad(yaw), rad(-pitch));
        auto sun = orientation(rad(133), rad(35)).forward;
        auto eye = zenith * height * .5 + (axes.right * jitter + axes.up * (jitter * .71)) / pixels;
        View view{pack(axes.right, .5 * w / pixels),
                  pack(axes.up, .5 * h / pixels),
                  pack(axes.forward),
                  pack(eye),
                  pack(sun),
                  {float(mode), float(pixels)}};
        auto s = tree / 4, k = tree % 4;
        uint32_t seed = (k << 12) | (((k * 138 + s * 17) & 2047) << 16);
        static_cast<Tree *>(instances.ptr)[tree] = {
            {0, 0, 0, float(height)},
            {height < 10. ? 2.03f : nominal[s], 0, std::bit_cast<float>(seed), float(s)}};
        VkViewport vp{float(col * w), float(row * h), float(w), float(h), 0, 1};
        VkRect2D rect{{col * w, row * h}, {uint32_t(w), uint32_t(h)}};
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &rect);
        pass.bind(cmd, 0, &view);
        draw(cmd, mode, 1, tree);
    }

    void gallery() {
        for (double pitch : {0., 24., 67.}) {
            auto cmd = gpu.begin();
            start(cmd);
            for (int i = 0; i < 12; i++) {
                for (int row = 0; row < 4; ++row) {
                    int mode = row == 0 ? 0 : row + 1;
                    panel(cmd, mode, i, row, extent.width / 12, extent.height / 4, i, 12., pitch,
                          16., 12.);
                }
            }
            save(cmd, "gallery" + std::to_string(int(pitch)) + ".png");
        }
    }

    void stats() {
        int w = extent.width / 5, h = extent.height / 3;
        for (double height : {16., 7.33}) {
            for (double pixels : {height > 10. ? 8. : 12., 3., 1.}) {
                Error err[5][3]{};
                for (int k = 0; k < 24; ++k) {
                    auto cmd = gpu.begin();
                    start(cmd);
                    double pitch =
                        std::array<double, 8>{0., 14., 28., 43., 58., 72., 88., -25.}[k % 8];
                    for (int i = 0; i < 12; ++i) {
                        for (int mode = 0; mode < 5; ++mode) {
                            panel(cmd, mode, mode * 4 + i % 4, i / 4, w / 4, h, i, 137.51 * k + 4.,
                                  pitch, height, pixels, std::fmod(k * .73, 1.));
                        }
                    }
                    save(cmd, "");
                    auto *p = static_cast<uint32_t *>(rgba.ptr);
                    for (int s = 0; s < 3; ++s) {
                        for (int m = 1; m <= 4; ++m) {
                            auto *ref = p + s * h * extent.width;
                            err[m][s].add(ref, ref + m * w, w, h, extent.width, p[0]);
                        }
                    }
                }
                printf("height %.2f density %.1f px/m\n", height, pixels);
                for (int s = 0; s < 3; ++s) {
                    printf("s%d", s);
                    for (int m = 1; m <= 4; ++m) {
                        printf(" %s", m == 1 ? "game" : m == 2 ? "fine" : m == 3 ? "main" : "oval");
                        err[m][s].print();
                    }
                    puts("");
                }
            }
        }
    }

    void bench(int repeats) {
        auto axes = orientation(0., rad(-5.));
        double ty = std::tan(rad(28.)), tx = ty * extent.width / extent.height;
        double focal = .5 * extent.height / ty;
        View v{pack(axes.right, tx),
               pack(axes.up, ty),
               pack(axes.forward),
               pack(zenith * 46., 1.),
               pack(orientation(rad(133), rad(35)).forward),
               {1.f, float(focal)}};
        uint32_t random = 49483;
        auto next = [&]() {
            random = 1664525u * random + 1013904223u;
            return (random >> 8) / 16777216.;
        };
        int count = 0, multi = 0, fine = 0;
        auto *trees = static_cast<Tree *>(instances.ptr);
        constexpr double spacing = 4.8;
        for (double y = 95.; y < 2400.; y += spacing) {
            for (double x = -y * tx; x < y * tx; x += spacing) {
                double h = 6. + 9. * next(), r = 1.5 + 1.6 * next();
                double z = std::max(0., y - 380.) * (.09 + .18 * std::sin(x * .004)) + .052 * x;
                V3 pos{x + spacing * .76 * next(), y + spacing * .76 * next(), z};
                auto p = axes.local(pos - v.eye.xyz());
                double d = length(p);
                if (d < 120. || d > 2350. || std::abs(p.x) > p.y * tx + 5. ||
                    std::abs(p.z) > p.y * ty + 20.) {
                    continue;
                }
                if (count >= int(maxTrees)) {
                    throw std::runtime_error("instance limit");
                }
                double px = r * focal / d;
                multi += px >= 3.2;
                fine += px > 4.5;
                uint32_t seed = uint32_t(next() * 134217728.);
                trees[count++] = {
                    pack(pos, h),
                    {float(r), 0, std::bit_cast<float>(seed), float(int(next() * 3.))}};
            }
        }
        printf("%d trees, %d multi-view, %d detail eligible\n", count, multi, fine);
        for (int mode : {4, 1, 3}) {
            v.config.x = float(mode);
            auto submit = [&](VkCommandBuffer cmd) {
                start(cmd);
                pass.bind(cmd, 0, &v);
                draw(cmd, mode, count);
            };
            auto image = gpu.begin();
            submit(image);
            save(image, "stand" + std::to_string(mode) + ".png");
            if (repeats < 1) {
                continue;
            }
            VkQueryPool query{};
            VkQueryPoolCreateInfo info{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            info.queryType = VK_QUERY_TYPE_TIMESTAMP;
            info.queryCount = repeats * 2;
            VK_TRY(vkCreateQueryPool(gpu.device, &info, nullptr, &query));
            auto cmd = gpu.begin();
            for (int i = 0; i < 4; i++) {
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
            std::vector<uint64_t> t(info.queryCount);
            VK_TRY(vkGetQueryPoolResults(gpu.device, query, 0, info.queryCount, t.size() * 8,
                                         t.data(), 8,
                                         VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT));
            vkDestroyQueryPool(gpu.device, query, nullptr);
            std::vector<double> ms;
            for (int i = 0; i < repeats; ++i) {
                ms.push_back((t[2 * i + 1] - t[2 * i]) * gpu.properties.limits.timestampPeriod *
                             1e-6);
            }
            std::sort(ms.begin(), ms.end());
            printf("mode%d n%d ms median %.3f p95 %.3f p99 %.3f\n", mode, repeats, ms[repeats / 2],
                   ms[int(.95 * repeats)], ms[int(.99 * repeats)]);
        }
    }
};
} // namespace

int main(int argc, char **argv) {
    outputFolder = std::filesystem::path(argv[0]).parent_path();
    auto lib = build();
    std::string mode = argc > 1 ? argv[1] : "gallery";
    if (mode == "bench") {
        Lab p(lib, {1920, 1080});
        p.bench(argc > 2 ? atoi(argv[2]) : 16);
    } else if (mode == "gallery") {
        Lab p(lib, {1536, 960});
        p.gallery();
    } else {
        Lab p(lib, {1920, 480});
        p.stats();
    }
}
