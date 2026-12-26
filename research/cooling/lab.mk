# Optional isolated S.4 installation checks, including during integration.
COOLING_PLANE := $(filter-out $(BUILD)/engine/cooling.o,$(PLANE)) $(BUILD)/engine/cooling.o
$(BUILD)/cooling: $(BUILD)/tests/cooling.o $(COOLING_PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@

COOLING_LIGHT := $(addprefix $(BUILD)/engine/,gpu.o pass.o frames.o aircraftlight.o)
COOLING_SHADERS := $(addprefix $(BUILD)/shaders/,aircraftlight.comp.spv aircraftlight_project.comp.spv)
$(BUILD)/cooling-light: $(BUILD)/research/cooling/visibility.o $(COOLING_PLANE) $(COOLING_LIGHT) | $(COOLING_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
-include $(wildcard $(BUILD)/research/cooling/*.d)

$(BUILD)/cooling-shot: $(BUILD)/research/cooling/inspect.o $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
