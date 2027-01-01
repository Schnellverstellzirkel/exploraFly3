#pragma once
#include "camera_pipeline.hpp"
#include "sun_field.hpp"
#include "roadway.hpp"
#include "vehicles.hpp"
#include "approach_track.hpp"
#include "traveler.hpp"

namespace fly {
struct Approach {
    static constexpr int hz = ApproachTrack::hz, samples = ApproachTrack::samples;
    static constexpr double length = ApproachTrack::length;
    ApproachTrack track;
    double elevation{};
    Buffer parameters;
    Buffer cockpit;
    VkDeviceSize firstIndex{};
    std::vector<traveler::Batch> cabinBatches;
    Buffer props;
    HeightMesh ground;
    Buffer roads, markings;
    std::vector<RoadSpan> decks;
    Vehicles vehicles;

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
    Image nearDem, farDem, airfield, valley, glass, screen;
    uint32_t count{}, propCount{}, thinCount{};
    Pass runway, worldProps, wire, cabin, land;
    void create(const Gpu &gpu, CameraPipeline &imager);
    ApproachView sample(double seconds, double compensation = 0.) const {
        return track.sample(seconds, compensation);
    }
    void record(Frame &frame, CameraPipeline &imager, const ApproachView &view, double seconds,
                bool recording);
};
} // namespace fly
