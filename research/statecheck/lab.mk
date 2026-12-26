# Private numerical tests. Load after the main makefile.
$(BUILD)/statecheck: $(BUILD)/tests/statecheck.o $(FLIGHT) $(GROUND) $(BUILD)/engine/patches.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/statecheck-water: $(BUILD)/tests/statecheck-water.o $(BUILD)/engine/lakes.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/statecheck-terrain: $(BUILD)/tests/statecheck-terrain.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@

# Probe the production synthesis, filtering and water fragment functions directly.
SURFACE_INCLUDES ?= -DSTATECHECK_GUSTS
$(BUILD)/tests/statecheck-surface.o: CPPFLAGS += -DSTATECHECK_GUSTS
$(BUILD)/shaders/statecheck-surface.comp.spv: research/statecheck/surface.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 $(SURFACE_INCLUDES) -Ishaders --depfile $@.d $< -o $@
$(BUILD)/statecheck-surface: $(BUILD)/tests/statecheck-surface.o $(BUILD)/engine/wavebalance.o $(BUILD)/engine/frames.o $(WAVES) $(GPU) | $(FFT) $(BUILD)/shaders/statecheck-surface.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/statecheck-partition: $(BUILD)/research/statecheck/partition.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/statecheck-frames: $(BUILD)/research/statecheck/waterframes.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/statecheck-windresponse: $(BUILD)/research/statecheck/windresponse.o
	$(CXX) $(LDFLAGS) $^ -o $@
