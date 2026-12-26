# Optional laboratory, invoked with -f Makefile -f research/discipline/lab.mk.
# Keep these targets out of the default project build and test matrix.
$(BUILD)/discipline-coverage: $(BUILD)/tests/discipline-coverage.o $(BUILD)/engine/shadow.o $(BUILD)/engine/frames.o $(GPU) | $(BUILD)/shaders/shadow.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/discipline-caps: $(BUILD)/tests/discipline-caps.o $(BUILD)/engine/gpu.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/discipline-screen: $(BUILD)/tests/discipline-screen.o $(BUILD)/engine/frames.o $(BUILD)/engine/optics.o $(GPU) | \
    $(addprefix $(BUILD)/shaders/,print.comp.spv optics.comp.spv optics_meter.comp.spv print.native.comp.spv optics.native.comp.spv)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/discipline-scene: $(BUILD)/tests/discipline-scene.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) -Wl,--wrap=vkCreateDescriptorSetLayout $^ $(LDLIBS) -lpng -lzstd -o $@
.PHONY: discipline-spirv
discipline-spirv: $(BUILD)/discipline-caps $(SHADERS) $(GAME_SHADERS)
	python3 research/discipline/spirv.py $^
