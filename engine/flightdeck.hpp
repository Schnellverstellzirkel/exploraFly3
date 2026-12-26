#pragma once
#include "frames.hpp"
#include <limits>
#include <memory>
#include <string_view>

namespace fly {
struct Airframe;
class Telemetry;

struct FlightdeckData {
    bool help{}, performance{}, telemetry{};
    const Airframe *aircraft{};
    double agl = std::numeric_limits<double>::quiet_NaN(); // metres above the local surface
    const Telemetry *timing{};
    // Empty status selects the aircraft's current flight mode.
    std::string_view status;
    std::string_view credit = "Survey credits and licences   /   assets/SOURCES.md";
    bool hints{}, glasses{}, azerty{};
};

// Independent of render size and temporal history. Create once per device.
// Call after the display pass and before present or screenshot readback.
class Flightdeck {
  public:
    Flightdeck();
    ~Flightdeck();
    void create(const Gpu &gpu, const Image &final);
    bool draw(Frame &frame, const Image &final, const FlightdeckData &data);

  private:
    struct State;
    std::unique_ptr<State> state;
};
} // namespace fly
