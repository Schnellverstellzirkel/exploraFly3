#pragma once
#include "camera_pipeline.hpp"

namespace fly {
struct ApproachView {
    Camera camera;
    AirView cabin;
    double exposure = 12.;
    double phase = 1.592, sweepX = -3.30, sweepY = .188;
    double radiansPerSecond = 212.;
};

struct Approach {
    Buffer parameters;
    Buffer cockpit;
    Image depth;
    uint32_t count{};
    Pass runway, cabin;
    void create(const Gpu &gpu, CameraPipeline &imager);
    ApproachView sample(double seconds) const;
    void record(Frame &frame, CameraPipeline &imager, const ApproachView &view, double seconds,
                bool recording);
};
} // namespace fly
