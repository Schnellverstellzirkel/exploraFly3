# Explicit targets only. These probes are independent of the frame renderer.
$(BUILD)/grime: $(BUILD)/tests/grime.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/grime.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(BUILD)/shaders/grime.comp.spv: research/grime/grime.comp shaders/grime.glsl
	@mkdir -p $(@D)
	$(GLSL) -V --target-env vulkan1.2 -Ishaders $< -o $@

# Alternate the old and new fragment pipelines in four-frame batches.
# All instrumentation is confined to this standalone target.
$(BUILD)/grime-pairs: $(BUILD)/grime-lab/probe.o $(filter-out $(BUILD)/engine/pass.o,$(RENDER)) $(FLIGHT) | $(SHADERS) $(BUILD)/shaders/grimeBefore.frag.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@

$(BUILD)/grime-lab/probe.o: research/grime/interleave.py engine/pass.cpp tests/wyvern-shot.cpp
	@mkdir -p $(@D)
	python3 $< probe > $(@D)/probe.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $(@D)/probe.cpp -o $@

$(BUILD)/shaders/grimeBefore.frag.spv: research/grime/interleave.py shaders/wyvern.frag shaders/skin.glsl $(BUILD)/shaders/wyvern.frag.spv
	@mkdir -p $(@D)
	python3 $< shader > $(@D)/grimeBefore.frag
	$(GLSL) -V --target-env vulkan1.2 -Ishaders $(@D)/grimeBefore.frag -o $@

-include $(wildcard $(BUILD)/grime-lab/probe.d)
