#pragma once
#include "camera_pipeline.hpp"
#include "sun_field.hpp"
#include "roadway.hpp"

namespace fly {
struct ApproachView {
    Camera camera;
    AirView cabin;
    double compensation{};
    double phase{}, sweepX{}, sweepY{}, radiansPerSecond{};
};

struct Approach {
    static constexpr int hz = 30, samples = 930;
    static constexpr double length = double(samples) / hz;
    using Key = std::array<float, 16>;
    std::array<Key, samples> path;
    Buffer parameters;
    Buffer cockpit;
    VkDeviceSize firstIndex{};
    Buffer props;
    HeightMesh ground;
    Buffer roads, markings;
    std::vector<RoadSpan> decks;

    double surface(double x, double y) const {
        double z = ground.height(x, y);
        for (const auto &span : decks) {
            z = span.elevation(x, y, z);
        }
        return z;
    }

    SunField sun;
    Stand woodland;
    Buffer groundPoints, groundFaces;
    Image depth;
    F4 nearBounds{}, coverBounds{};
    Image nearDem, farDem, airfield, glass, screen;
    uint32_t count{}, propCount{}, thinCount{};
    Pass runway, worldProps, wire, cabin, land;
    void create(const Gpu &gpu, CameraPipeline &imager);
    ApproachView sample(double seconds, double compensation = 0.) const;
    void record(Frame &frame, CameraPipeline &imager, const ApproachView &view, double seconds,
                bool recording);
};
} // namespace fly
