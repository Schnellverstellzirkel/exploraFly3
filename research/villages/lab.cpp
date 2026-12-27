#include "views.hpp"
#include "villages.hpp"
#include "villages_footing.hpp"
#include "png.hpp"
#if __has_include("lanes_bridge.hpp")
#include "lanes_bridge.hpp"
#endif
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>
#include <numeric>
#include <stdexcept>
using namespace fly;
using Clock = std::chrono::steady_clock;

namespace fly {
Villages *candidate{};
bool active = true;
double drawUs = 0, createMs = 0;

void createVillageLab(const Gpu &gpu, const Terrain &field, Binding scene, const Image &shadow,
                      const Image &cloudShade, const Image &scatter, const Image &through,
                      const Image &view, const Image &grove, const Image &aircraft) {
    auto begin = Clock::now();
    std::vector<village::Structure> extras;
#if __has_include("lanes_bridge.hpp")
    if (std::getenv("VILLAGE_BRIDGES")) {
        extras = std::getenv("VILLAGE_RAILS") ? lanes::structures(field) : lanes::bridges(field);
    }
#endif
    candidate->create(gpu, scene, shadow, cloudShade, scatter, through, grove, aircraft,
                      extras, &view);
    createMs = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
}

void drawVillageLab(VkCommandBuffer cmd, uint32_t frame, const Camera &camera, Image &hdr,
                    Image &depth, Frame *timer, float density, float clearance) {
    auto begin = Clock::now();
    if (active) {
        candidate->draw(cmd, frame, camera, hdr, depth, density, clearance);
    }
    drawUs = std::chrono::duration<double, std::micro>(Clock::now() - begin).count();
    measure(timer, "villages");
}
} // namespace fly

namespace {
struct Pose {
    const char *name;
    Point target;
    double range, yaw, pitch, fov;
};

constexpr Pose poses[]{{"olden", {}, 0, 0, 0, 0},
                       {"farms", {5515, 3940, 19}, 325, 136, 28, 47},
                       {"home", {5592.44, 4057.70, 22.86}, 27, 61, 23, 48},
                       {"barn", {5575.38, 3971.95, 23}, 38, 314, 16, 49},
                       {"cabins", {4148, 2357, 8.5}, 38, 90, 18, 53},
                       {"banks", {5445, 3815, 15}, 63, 87, 16, 49},
                       {"entry", {5553.61, 3923.89, 23}, 15, 85, 11, 54},
                       {"gable", {5607.9, 4029.4, 25}, 21, 20, 7, 48},
                       {"shore", {5320, 3805, 2}, 41, 94, 12, 52},
                       {"low", {5560, 3980, 22}, 124, 161, 9, 51},
                       {"alpine", {6228, 3215, 386}, 64, 60, 29, 53},
                       {"top", {5608, 4077, 22}, 54, 181, 70, 53},
                       {"row", {5256, 4510, 18}, 87, 75, 27, 56},
                       {"bridge", {5297, 4086, 30}, 0, 25, 17, 42},
                       {"rail", {5315, 4121, 4}, 0, 25, -3, 42}};

void pose(Scene &s, unsigned i, double shift) {
    auto p = poses[i];
    if (i) {
        auto a = orientation(rad(p.yaw + shift), rad(-p.pitch));
        s.camera = {p.target - a.forward * p.range, a, rad(p.fov)};
        s.light = {
            orientation(rad(p.range ? 212. : 193.), rad(p.range ? (i == 9 ? 23. : 43.) : 51.))
                .forward,
            12};
        s.density = 206.;
    }
}

void output(const char *root, VkExtent2D size, const Buffer &rgba, const char *name) {
    std::string path = std::string(root) + "/" + name + ".png";
    savePng(path.c_str(), size, rgba);
    printf("%s  %u + %u buildings\n", path.c_str(), candidate->batches[0].count,
           candidate->batches[1].count);
}

void summary(const char *tag, std::vector<double> &values) {
    std::sort(values.begin(), values.end());
    auto q = [&](double t) { return values[size_t(t * (values.size() - 1))]; };
    printf("%s %.3f %.3f %.3f %.3f %.3f\n", tag,
           std::accumulate(values.begin(), values.end(), 0.) / values.size(), q(.5), q(.95), q(.99),
           values.back());
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2) {
        throw std::runtime_error("villages-lab OUTPUT_DIR [BENCHMARK_COUNT [WARM [MODE]]]");
    }
    auto v = reference("olden");
    int n = argc > 2 ? std::atoi(argv[2]) : 0;
    int warm = argc > 3 ? std::atoi(argv[3]) : 12;
    int mode = argc > 4 ? std::atoi(argv[4]) : 0;
    if (n < 0 || n > 5000 || warm < 1 || warm > 1000) {
        throw std::runtime_error("Bad sample count");
    }
    auto size = n ? VkExtent2D{1920, 1080} : v.extent;
    Terrain field;
    field.load({&v.map, 1}, 1);
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    Villages town;
    candidate = &town;
    town.shadows = std::getenv("VILLAGE_SKIP_SHADOWS") == nullptr;
    renderer.create(gpu, field, size);
    Frames queue;
    queue.create(gpu, true);
    printf(
        "Device %s %u x %u. Scene from © Kartverket CC BY 4.0, see research/villages/README.md\n",
        gpu.properties.deviceName, size.width, size.height);
    printf("GPU creation after land layout %.3f ms, immutable %zu bytes, mapped %zu bytes, host %zu bytes, %u + %u "
           "triangles per LOD\n",
           createMs, size_t(town.geometry.size), size_t(town.instances.size),
           town.roofs.capacity() * sizeof(Villages::Building) +
               town.stairs.capacity() * sizeof(village::TreadCurve),
           town.ranges[0].count / 3, town.ranges[1].count / 3);

    if ((mode == 2 || mode == 3) && !n) {
        const bool moving = mode == 3;
        double range = 0.;
        Buffer copy;
        const size_t count = size.width * size.height;
        copy.create(gpu, 4ull * count, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        unsigned submitted = 0;
        using Values = std::vector<float>;
        auto sample = [&](unsigned where, bool with, double dx, double dy, int stack) {
            Scene scene = v.scene;
            pose(scene, where, 0);
            scene.temporal = stack > 1;
            scene.sensor.automatic = false;
            active = with;
            scene.camera.offsetX = 2. * dx / size.width;
            scene.camera.offsetY = 2. * dy / size.height;
            for (int i = 0; i < stack; ++i) {
                if (moving) {
                    // Approach at 120 m/s and 120 Hz. Both reference and
                    // temporal captures end at the same instant and pose.
                    double remaining = stack - i - 1;
                    scene.time = 4. - remaining / 120.;
                    scene.camera.eye =
                        poses[where].target - scene.camera.axes.forward * (range + remaining);
                }
                auto &f = queue.slots[submitted++ % framesInFlight];
                f.wait();
                auto cmd = f.begin();
                renderer.record(cmd, f.index, field, scene, &f);
                if (i == stack - 1) {
                    renderer.final.readback(cmd, copy);
                }
                f.submit();
            }
            queue.drain();
            auto src = static_cast<uint8_t *>(copy.ptr);
            Values result(count);
            for (size_t j = 0; j < count; ++j) {
                result[j] = src[j * 4] * .2126f + src[j * 4 + 1] * .7152f + src[j * 4 + 2] * .0722f;
            }
            return result;
        };
        // Reference integration on the same display transfer function.
        // Cell centres tile a single output pixel and leave the geometry fixed.
        constexpr unsigned cases[] = {0, 1, 2, 6};
        constexpr double passes[] = {325., 248., 210., 172., 108., 64.};
        for (unsigned test = 0; test < (moving ? std::size(passes) : std::size(cases)); ++test) {
            unsigned where = moving ? 1u : cases[test];
            range = moving ? passes[test] : poses[where].range;
            renderer.optics.reset();
            if (moving) {
                printf("Farm approach at %.0f m\n", range);
            }
            Values withheld = sample(where, false, 0., 0., 1);
            Values centre = sample(where, true, 0., 0., 1);
            Values integrated(count);
            for (int dy = 0; dy < 4; ++dy) {
                for (int dx = 0; dx < 4; ++dx) {
                    auto q = sample(where, true, (dx - 1.5) * .25, (dy - 1.5) * .25, 1);
                    for (size_t i = 0; i < count; ++i) {
                        integrated[i] += q[i] * (1.f / 16);
                    }
                }
            }
            Values temporal = sample(where, true, 0., 0., warm);
            std::vector<unsigned char> selected(count);
            for (size_t i = 0; i < count; ++i) {
                selected[i] = std::abs(centre[i] - withheld[i]) > 14.f;
            }
            for (int radius : {0, 1}) {
                uint64_t seen = 0;
                double raw = 0, aa = 0;
                for (uint32_t y = 1; y < size.height - 1; ++y) {
                    for (uint32_t x = 1; x < size.width - 1; ++x) {
                        size_t i = y * size.width + x;
                        if (!selected[i]) {
                            continue;
                        }
                        if (radius && !(selected[i - 1] && selected[i + 1] &&
                                        selected[i - size.width] && selected[i + size.width])) {
                            continue;
                        }
                        double a = centre[i] - integrated[i], b = temporal[i] - integrated[i];
                        raw += a * a;
                        aa += b * b;
                        ++seen;
                    }
                }
                printf(
                    "%s %s %llu samples. RMS vs 4x4 box, native %.3f, temporal %.3f (%d frames)\n",
                    poses[where].name, radius ? "inside" : "all",
                    static_cast<unsigned long long>(seen),
                    std::sqrt(raw / std::max(1., double(seen))),
                    std::sqrt(aa / std::max(1., double(seen))), warm);
            }
        }
        return 0;
    }
    if (!n) {
        Buffer copy;
        copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        unsigned i = 0;
        auto shoot = [&](const char *name, unsigned where, bool with) {
            renderer.optics.reset();
            Scene s = v.scene;
            s.sensor.automatic = false;
            if (mode == 4 || mode == 5) {
                if (!where || where > town.roofs.size()) {
                    throw std::runtime_error("Missing entrance");
                }
                const auto &house = town.roofs[where - 1];
                auto support = village::Footing::unpack(house.support);
                auto use = house.finish & 255u;
                bool home = use == 0 || use == 2;
                double direction =
                    home ? .125 * ((house.dimension >> 8) & 255) : .125 * (house.dimension & 255);
                V3 u{int16_t(house.axis) / 32767., int16_t(house.axis >> 16) / 32767., 0};
                V3 outward = home ? cross(u, zenith) : u;
                auto target = house.anchor + outward * (direction + (home ? .46 : -.29)) +
                              zenith * (support.sill + 1.24);
                double heading = std::atan2(-outward.x, -outward.y) + rad((where & 1) ? 21. : -17.);
                auto facing = orientation(heading, rad(mode == 4 ? -12. : -16.));
                double range = mode == 4 ? 10. : 310.;
                s.camera = {target - facing.forward * range, facing, rad(mode == 4 ? 39. : 2.)};
                s.light = {orientation(rad(212.), rad(43.)).forward, 12};
                s.density = 206.;
            } else {
                pose(s, where, 0);
            }
            s.temporal = mode != 0;
            active = with;
            for (int k = 0; k < (mode ? warm : 1); ++k) {
                auto &f = queue.slots[i++ % framesInFlight];
                f.wait();
                auto cmd = f.begin();
                renderer.record(cmd, f.index, field, s, &f);
                if (k == (mode ? warm : 1) - 1) {
                    renderer.final.readback(cmd, copy);
                }
                f.submit();
            }
            queue.drain();
            output(argv[1], size, copy, name);
        };
        if (mode == 4 || mode == 5) {
            for (unsigned id :
                 {3u, 12u, 16u, 23u, 36u, 37u, 45u, 52u, 59u, 72u, 88u, 89u, 110u, 118u}) {
                char name[32];
                std::snprintf(name, sizeof(name), "entry-%03u-%s", id, mode == 4 ? "10m" : "2deg");
                shoot(name, id, true);
            }
            return 0;
        }
        shoot("empty", 0, false);
        for (unsigned j = 0; j < std::size(poses); ++j) {
            shoot(poses[j].name, j, true);
        }
        return 0;
    }

    auto run = [&](unsigned where, bool with) {
        std::vector<double> cpu(n), stage(n), total(n);
        active = with;
        auto collect = [&](const Frame &f, int index) {
            if (index < 0 || index >= n) {
                return;
            }
            total[index] = f.report.total * 1000.;
            for (unsigned k = 0; k < f.report.count; ++k) {
                if (std::string_view(f.report.names[k]) == "villages") {
                    stage[index] = f.report.ms[k] * 1000.;
                }
            }
        };
        for (int i = 0; i < n + warm; ++i) {
            auto &f = queue.slots[i % framesInFlight];
            f.wait();
            collect(f, i - warm - int(framesInFlight));
            auto cmd = f.begin();
            Scene s = v.scene;
            pose(s, where, 4. * std::sin((i - warm) * .015));
            s.time = double(i) / 120.;
            renderer.record(cmd, f.index, field, s, &f);
            if (i >= warm) {
                cpu[i - warm] = drawUs;
            }
            f.submit();
        }
        queue.drain();
        for (int i = n + warm - int(framesInFlight); i < n + warm; ++i) {
            collect(queue.slots[i % framesInFlight], i - warm);
        }
        printf("%s %s, %u + %u buildings. us mean p50 p95 p99 max\n", poses[where].name,
               with ? "on" : "off", town.batches[0].count, town.batches[1].count);
        summary("CPU", cpu);
        summary("GPU", stage);
        summary("Frame", total);
    };
    for (unsigned where : {0u, 1u, 2u, 9u}) {
        if (mode != 1) {
            run(where, false);
        }
        run(where, true);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
