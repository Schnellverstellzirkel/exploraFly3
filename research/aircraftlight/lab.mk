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
