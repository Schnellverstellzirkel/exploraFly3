LIGHT_GPU := $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/frames.o
LIGHT_SHADERS := $(BUILD)/shaders/aircraftlight.comp.spv $(BUILD)/shaders/aircraftlight_project.comp.spv
LIGHT_OBJS := $(BUILD)/engine/aircraftlight.o
-include $(wildcard $(BUILD)/research/aircraftlight/*.d)

$(BUILD)/aircraftlight-time: $(BUILD)/research/aircraftlight/treetime.o $(PLANE) $(LIGHT_GPU)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/aircraftlight-metrics: $(BUILD)/research/aircraftlight/metrics.o $(LIGHT_OBJS) $(PLANE) $(LIGHT_GPU) | $(LIGHT_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/aircraftlight-direct: $(BUILD)/research/aircraftlight/direct.o $(LIGHT_OBJS) $(PLANE) $(LIGHT_GPU)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/aircraftlight-brakes: $(BUILD)/research/aircraftlight/brakes.o $(LIGHT_OBJS) $(PLANE) $(LIGHT_GPU)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/aircraftlight-frames: $(BUILD)/research/aircraftlight/frames.o $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/aircraftlight-pilot: $(BUILD)/tests/pilot-shot.o $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/aircraftlight-terminator: $(BUILD)/research/aircraftlight/terminator.o $(LIGHT_OBJS) $(PLANE) $(LIGHT_GPU)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(BUILD)/shaders/atlas.vert.spv: research/aircraftlight/atlas.vert
	@mkdir -p $(@D)
	$(GLSL) -V --target-env vulkan1.2 -Ishaders --depfile $@.d $< -o $@
$(BUILD)/shaders/atlas-compact.vert.spv: research/aircraftlight/atlas.vert
	@mkdir -p $(@D)
	$(GLSL) -V --target-env vulkan1.2 -DCOMPACT -Ishaders --depfile $@.d $< -o $@
$(BUILD)/aircraftlight-atlas: $(BUILD)/research/aircraftlight/atlas.o $(LIGHT_OBJS) $(PLANE) $(LIGHT_GPU) | $(BUILD)/shaders/wyvern.vert.spv $(BUILD)/shaders/atlas.vert.spv $(BUILD)/shaders/atlas-compact.vert.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

.cache/aircraftlight/aircraft-ab.cpp: research/aircraftlight/compare.py engine/aircraft.cpp
	python3 $<
$(BUILD)/aircraftlight-compare: $(BUILD)/research/aircraftlight/compare.o $(BUILD)/.cache/aircraftlight/aircraft-ab.o $(filter-out $(BUILD)/engine/aircraft.o,$(RENDER)) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/.cache/aircraftlight/aircraft-ab.d
$(BUILD)/aircraftlight-glass: $(BUILD)/research/aircraftlight/glass.o $(LIGHT_OBJS) $(PLANE) $(LIGHT_GPU)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

LIGHT_PANES := $(BUILD)/engine/aircraftlight_glass.o
LIGHT_LAYER := $(BUILD)/shaders/aircraftlight_glass.vert.spv $(BUILD)/shaders/aircraftlight_glass.frag.spv
$(BUILD)/shaders/panes.comp.spv: research/aircraftlight/panes.comp
	@mkdir -p $(@D)
	$(GLSL) -V --target-env vulkan1.2 -Ishaders --depfile $@.d $< -o $@
$(BUILD)/aircraftlight-panes: $(BUILD)/research/aircraftlight/panes.o $(LIGHT_OBJS) $(PLANE) $(LIGHT_PANES) $(LIGHT_GPU) | $(LIGHT_LAYER) $(BUILD)/shaders/panes.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/aircraftlight-edge: $(BUILD)/research/aircraftlight/edge.o $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
.cache/aircraftlight/aircraft-cabin.cpp: research/aircraftlight/compare.py engine/aircraft.cpp
	python3 $< --focus
$(BUILD)/research/aircraftlight/cabin.o: research/aircraftlight/compare.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DCOCKPIT_SHADOW -MMD -MP -c $< -o $@
$(BUILD)/aircraftlight-cabin: $(BUILD)/research/aircraftlight/cabin.o $(BUILD)/.cache/aircraftlight/aircraft-cabin.o $(filter-out $(BUILD)/engine/aircraft.o,$(RENDER)) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/.cache/aircraftlight/aircraft-cabin.d
$(BUILD)/aircraftlight-cabin-accuracy: $(BUILD)/research/aircraftlight/cabin_accuracy.o $(LIGHT_OBJS) $(PLANE) $(LIGHT_GPU)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
