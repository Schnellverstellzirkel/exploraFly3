#include "approach.hpp"
#include "journey.hpp"
#include "png.hpp"
#include "probe.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace fly;

namespace {
// Sample before temporal reconstruction or the display transform. The
// separation by sign is diagnostic only and never used to set exposure.
void report(const research::Radiance &probe) {
    std::vector<float> fields[2];
    for (auto v : probe.values()) {
        fields[v.w < 0].push_back(float(dot(v.xyz(), {.2126, .7152, .0722})));
    }
    for (int k = 0; k < 2; ++k) {
        auto &v = fields[k];
        if (!v.empty()) {
            auto mid = v.begin() + v.size() / 2;
            std::nth_element(v.begin(), mid, v.end());
            std::printf("linear,%s,%zu,%.9g\n", k ? "airframe" : "exterior", v.size(), *mid);
        }
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 4) {
        throw std::runtime_error("scan DIRECTORY WIDTH "
                                 "steady|motion|replay|tele|bench|phase|traveler|landing|glasses");
    }
    const std::filesystem::path dir(argv[1]);
    const int width = std::atoi(argv[2]);
    const std::string mode(argv[3]);
    const bool airfield = mode == "traveler" || mode == "landing" || mode == "glasses";
    if (width < 256 || width > 3840 ||
        (mode != "steady" && mode != "motion" && mode != "replay" && mode != "tele" &&
         mode != "bench" && mode != "phase" && !airfield)) {
        throw std::runtime_error("Expected 256..3840px and a known scan");
    }
    std::filesystem::create_directories(dir);
    const auto trace = dir / "inspect.eft";
    Settings settings{.size = {unsigned(width), unsigned(width * 9 / 16)},
                      .map = StartMap::fjords,
                      .mount = 0,
                      .single = true};
    if (mode == "replay") {
        settings.replay = trace;
    }
    Gpu gpu;
    gpu.open();
    const auto size = settings.size;
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    research::Radiance probe;
    Frames queue;
    queue.create(gpu, true);

    // Same twelve held samples as the recorder. Wait for each fence to
    // isolate per-stage timestamps, keeping the two-slot meter latency.
    auto render = [&](CameraPipeline &pipeline, const std::string &name, int i, bool save,
                      auto draw) {
        auto &frame = queue.slots[(i + 12) % framesInFlight];
        if (i + 12 == int(framesInFlight) && mode != "replay") {
            pipeline.optics.prime();
        }
        const double fov = draw(frame);
        if (save) {
            pipeline.final.readback(frame.cmd, copy);
            if (name == "level") {
                probe.read(frame.cmd);
            }
        }
        frame.submit();
        frame.wait();
        if (save) {
            savePng((dir / (name + ".png")).c_str(), size, copy);
            if (name == "level") {
                report(probe);
            }
        }
        if (i < 0) {
            return;
        }
        const auto &times = frame.report;
        double meter = 0., resolve = 0., rotors = 0.;
        for (unsigned k = 0; k < times.count; ++k) {
            std::string_view stage = times.names[k];
            if (stage == "meter") {
                meter = times.ms[k];
            }
            if (stage == "resolve") {
                resolve = times.ms[k];
            }
            if (stage == "rotors") {
                rotors = times.ms[k];
            }
        }
        const auto &o = pipeline.optics;
        std::printf("%s,%d,%.8f,%.12g,%.9g,%.9g,%.7f,%.7f,%.7f,%.7f,%.9g\n", name.c_str(), i,
                    deg(fov), o.exposure.gain, o.focusDiopter(), o.cocScale(), meter, resolve,
                    times.total, rotors, o.exposure.shutter);
    };
    puts("name,frame,fovy,gain,diopters,pixels_per_diopter,meter_ms,resolve_ms,gpu_ms,"
         "rotors_ms,shutter_s");
    // At fixed pose and speed step through one blade interval. The
    // landing pair also includes the recorded aircraft and head motion.
    constexpr int phases = 24;
    if (airfield) {
        CameraPipeline camera;
        camera.allocateSensor(gpu, size);
        camera.createOptics(gpu);
        Approach approach;
        approach.create(gpu, camera);
        for (int i = -12; i < phases; ++i) {
            render(camera, mode + std::to_string(i), i, i >= 0, [&](Frame &frame) {
                const double t = 13. + (mode == "traveler" ? 0. : std::max(i, 0) / 30.);
                auto view = approach.sample(t);
                if (mode == "traveler") {
                    view.phase += std::max(i, 0) * (pi / phases);
                }
                frame.begin();
                approach.record(frame, camera, view, t, mode == "glasses");
                return view.camera.verticalFov;
            });
        }
        return 0;
    }

    Terrain field;
    loadWorld(field, settings);
    Renderer renderer;
    renderer.create(gpu, field, size);
    if (mode == "steady") {
        probe.create(gpu, renderer.hdr);
    }
    Journey journey(field, settings);
    journey.surface.lakes = &renderer.contactLakes;
    if (!journey.player) {
        for (int i = 0; i < 4 * Timeline::hz; ++i) {
            journey.step({});
        }
    }
    if (mode == "motion") {
        journey.beginRecording();
    }
    auto shot = [&](const std::string &name, int i, bool save) {
        render(renderer, name, i, save, [&](Frame &frame) {
            journey.sample(0.);
            if (mode == "phase") {
                const double delta = std::max(0, i) * (.5 * pi / phases);
                journey.scene.aircraft.frontAngle += delta;
                journey.scene.aircraft.rearAngle -= delta;
            }
            journey.render(frame, renderer);
            return journey.scene.camera.verticalFov;
        });
    };
    if (mode == "steady") {
        auto hold = [&](const std::string &name) {
            journey.cut = true;
            for (int i = -12; i <= 0; ++i) {
                shot(name, i, i == 0);
            }
        };
        hold("level");
        for (int k = 1; k <= 5; ++k) {
            journey.look(0, 0, 8.);
            hold("zoom" + std::to_string(k));
        }
        journey.select(0);
        journey.inspectChart(true, 1.);
        journey.snapLook();
        journey.step({});
        hold("chart");
    } else if (mode == "phase") {
        journey.look(0., 0., 8.);
        for (int i = -12; i < phases; ++i) {
            shot(mode + std::to_string(i), i, i >= 0);
        }
    } else {
        for (int i = -12; i <= 120; ++i) {
            if (i > 0) {
                if (mode == "motion") {
                    journey.inspectChart(i >= 8 && i < 70, 1. / 60.);
                } else if (mode == "tele") {
                    journey.look(0., 0., i >= 8 && i < 55 ? 1. : (i >= 70 ? -1. : 0.));
                }
                for (int k = 0; k < Timeline::hz / 60; ++k) {
                    journey.step({});
                }
            }
            shot(mode + std::to_string(i), i, mode != "bench" && i >= 0 && i % 4 == 0);
        }
        if (mode == "motion") {
            journey.save(trace.c_str());
        }
    }
} catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 2;
}
