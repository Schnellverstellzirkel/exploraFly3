#pragma once
#include "camera_pipeline.hpp"

namespace fly {
struct ApproachView {
    Camera camera;
    AirView cabin;
    double exposure = 12.;
};

struct Approach {
    Buffer parameters;
    Pass runway;
    void create(const Gpu &gpu, CameraPipeline &imager);
    ApproachView sample(double seconds) const;
    void record(Frame &frame, CameraPipeline &imager, const ApproachView &view, double seconds,
                bool recording);
};
} // namespace fly
