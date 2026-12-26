#include "views.hpp"
#include "lanes.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace fly;
using Clock = std::chrono::steady_clock;

namespace {
double mark(const Times &r, std::string_view stage) {
    if (stage == "total") {
        return r.total;
    }
    for (unsigned i = 0; i < r.count; i++) {
        if (stage == r.names[i]) {
            return r.ms[i];
        }
    }
    if (stage == "villages") return 0.;
    throw std::runtime_error("Missing GPU stage");
}

double q(std::vector<double> v, double p) {
    size_t i = size_t((v.size() - 1) * p);
    std::nth_element(v.begin(), v.begin() + i, v.end());
    return v[i];
}

void summary(const char *label, const std::vector<double> &x) {
    double sum = 0.;
    for (double v : x) {
        sum += v;
    }
    std::printf("%-10s %.5f %.5f %.5f %.5f\n", label, sum / x.size(), q(x, .5), q(x, .95),
                q(x, .99));
}
} // namespace

int main(int argc, char **argv) try {
    int pairs = argc > 1 ? std::atoi(argv[1]) : 144;
    if (pairs < 10 || pairs > 1000) {
        return 2;
    }
    bool low = argc > 2 && std::string_view(argv[2]) == "low";
    bool vatn = argc > 2 && std::string_view(argv[2]) == "vatn";
    bool guard = argc > 2 && std::string_view(argv[2]) == "guard";
    bool crossing = argc > 2 && std::string_view(argv[2]) == "crossing";
    bool roadsides = guard || crossing;
    if (roadsides) setenv("LANES_GUARDS", "1", 1);
    auto view = reference(vatn ? "vatn" : "olden");
    auto &scene = view.scene;
    scene.temporal = false;
    scene.density = 168;
    if (low) {
        scene.camera = {{5560., 4080., 92.}, orientation(rad(197), rad(-33), rad(-7)), rad(59)};
    }
    if (guard) {
        scene.camera = {{4077., 2180., 25.}, orientation(rad(26), rad(-13), rad(-5)), rad(58)};
    }
    if (crossing) {
        scene.camera = {{5406., 4103., 22.}, orientation(rad(301), rad(-13), rad(5)), rad(58)};
    }
    auto camera = scene.camera;
    VkExtent2D size = vatn ? VkExtent2D{1080, 1920} : VkExtent2D{1920, 1080};
    Terrain field;
    field.load({&view.map, 1}, 1);
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, size);
    auto batches = renderer.villages.extensions;
    if (roadsides && batches.size() < 4) throw std::runtime_error("No roadside batches installed");
    Frames queue;
    queue.create(gpu, true);
    constexpr int warm = 28;
    std::vector<Times> rows(2 * (pairs + warm));
    std::vector<double> cpu(rows.size());
    size_t maxDraws=0;
    for (int i = 0; i < int(rows.size()); ++i) {
        auto &frame = queue.slots[i % framesInFlight];
        frame.wait();
        if (i >= int(framesInFlight)) {
            rows[i - framesInFlight] = frame.report;
        }
        const double t = double(std::max(0, i / 2 - warm)) / pairs;
        scene.camera = camera;
        scene.time = t;
        scene.camera.eye = scene.camera.eye + camera.axes.forward * ((low ? 55. : 120.) * t);
        if (roadsides) {
            V3 move = camera.axes.forward * (30. * t);
            move.z = 0.;
            scene.camera.eye = camera.eye + move;
        }
        bool off = ((i % 2) ^ (i / 2 % 2)) == 0;
        renderer.noLanes = off && !roadsides;
        if (roadsides) {
            renderer.villages.extensions.assign(batches.begin(),off ? batches.begin()+3 : batches.end());
        }
        auto cmd = frame.begin();
        auto start=Clock::now();
        renderer.record(cmd, frame.index, field, scene, &frame);
        cpu[i]=std::chrono::duration<double, std::milli>(Clock::now()-start).count();
        if (roadsides && !off) {
            auto& e=renderer.villages.extensions;
            maxDraws=std::max(maxDraws,size_t(std::count_if(e.begin()+3,e.end(),[](auto&x){return x.visible;})));
        }
        frame.submit();
    }
    queue.drain();
    for (unsigned i = 0; i < framesInFlight; ++i) {
        rows[rows.size() - framesInFlight + i] = queue.slots[i].report;
    }
    std::printf(
        "GPU %s %ux%u, %s, %d adjacent AB/BA pairs after %d warmup pairs, %lu bytes table\n",
        gpu.properties.deviceName, size.width, size.height,
        guard ? "guard" : crossing ? "crossing" :
        low    ? "low"
        : vatn ? "vatn"
               : "olden",
        pairs, warm, static_cast<unsigned long>(renderer.laneTable.size));
    std::printf("ms         mean    p50      p95      p99\n");
    if (roadsides) std::printf("Maximum visible roadside batches %zu\n",maxDraws);
    for (auto stage : {"land", "mirror", "villages", "total", "cpu"}) {
        std::vector<double> a, b, delta;
        for (int i = warm; i < warm + pairs; i++) {
            auto at = [&](int k){return std::string_view(stage)=="cpu"?cpu[k]:mark(rows[k],stage);};
            double x = at(2 * i + i % 2), y = at(2 * i + 1 - i % 2);
            a.push_back(x);
            b.push_back(y);
            delta.push_back(y - x);
        }
        std::printf("%s\n", stage);
        summary("baseline", a);
        summary("lanes", b);
        summary("delta", delta);
    }
    std::vector<double> setup;
    auto path = std::getenv("LANES_ASSET");
    for (int i = 0; i < 12; ++i) {
        auto start = Clock::now();
        auto words = lanes::read(path ? path : "assets/lanes.efl");
        double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        if (i > 1) {
            setup.push_back(ms);
        }
    }
    summary("CPU read", setup);
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
