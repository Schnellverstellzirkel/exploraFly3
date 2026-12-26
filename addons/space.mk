check: $(BUILD)/visibility.ok
$(BUILD)/visibility: $(BUILD)/tests/visibility.o
	$(CXX) $(LDFLAGS) $^ -o $@

# Standalone coordinate and timing probe using the production shader functions.
$(BUILD)/shaders/pagebench%.comp.spv: research/space/pagecheck.comp shaders/pages.glsl shaders/view.glsl
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -DMETHOD=$* -Ishaders $< -o $@
$(BUILD)/space-gpu: $(BUILD)/research/space/gpucheck.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/frames.o | $(addprefix $(BUILD)/shaders/pagebench,0.comp.spv 1.comp.spv 2.comp.spv 3.comp.spv)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
-include $(BUILD)/research/space/gpucheck.d
