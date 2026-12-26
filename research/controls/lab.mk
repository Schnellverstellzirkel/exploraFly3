$(BUILD)/controls-column: $(BUILD)/tests/controls-column.o $(BUILD)/engine/column.o $(BUILD)/engine/loft.o
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD)/shaders/controls-%.spv: research/controls/%
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders --depfile $@.d $< -o $@
$(BUILD)/controls-gpu: $(BUILD)/research/controls/gpu.o $(BUILD)/engine/column.o $(BUILD)/engine/loft.o $(BUILD)/engine/pass.o $(BUILD)/engine/gpu.o $(BUILD)/engine/frames.o $(BUILD)/engine/png.o $(BUILD)/engine/lettering.o | $(addprefix $(BUILD)/shaders/,controls-pose.comp.spv controls-study.frag.spv wyvern.vert.spv)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -o $@
-include $(BUILD)/research/controls/gpu.d
$(BUILD)/controls-native: $(BUILD)/research/controls/native.o $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/controls/native.d
$(BUILD)/controls-sightline: $(BUILD)/research/controls/sightline.o $(BUILD)/engine/column.o $(BUILD)/engine/loft.o $(BUILD)/engine/aviator.o
	$(CXX) $(LDFLAGS) $^ -o $@
-include $(BUILD)/research/controls/sightline.d
$(BUILD)/controls-intersection: $(BUILD)/research/controls/intersection.o $(RENDER)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/controls/intersection.d
$(BUILD)/controls-gauges: $(BUILD)/research/cockpitmatch/measure.o $(RENDER)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/cockpitmatch/measure.d
