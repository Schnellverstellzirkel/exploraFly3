#pragma once
#include "aircraft.hpp"
#include "traveler_body.hpp"
#include <array>

namespace fly {
struct ApproachView {
    Camera camera;
    AirView cabin;
    double compensation{};
    double phase{}, sweepX{}, sweepY{}, radiansPerSecond{};
    V3 velocity{}, rates{};
    F4 aim{}; // yoke right and aft [-1, 1], throttle [0, 1], reserved

    traveler::Body body() const { return traveler::Body::fromCabin(cabin.centre, cabin.axes); }
};

class ApproachTrack {
  public:
    static constexpr int hz = 30, samples = 930;
    static constexpr double length = double(samples) / hz;

    explicit ApproachTrack(const char *filename = "assets/kerrville.track");
    ApproachView sample(double seconds, double compensation = 0.) const;

  private:
    using Key = std::array<float, 16>;
    std::array<Key, samples> path;

    struct Motion {
        V3 velocity, rates;
    };

    std::array<Motion, samples> motion;
    ApproachView pose(double seconds, double compensation) const;
};
} // namespace fly
