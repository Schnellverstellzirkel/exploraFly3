# Explicit research-only targets. No change to the game's renderer.
$(BUILD)/color-probe: $(BUILD)/research/color/probe.o $(RENDER) $(BUILD)/engine/survey.o | $(SHADERS) $(BUILD)/shaders/color.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@

$(BUILD)/research/color/probe.o: research/color/probe.cpp research/color/capture.py engine/renderer.cpp
	@mkdir -p $(@D)
	python3 research/color/capture.py bindings > $(@D)/color-bindings.inc
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I$(@D) -MMD -MP -c $< -o $@

$(BUILD)/shaders/color.comp.spv: research/color/capture.py $(BUILD)/shaders/land.comp.spv
	@mkdir -p $(@D)
	python3 $< shader > $(@D)/color.comp
	$(GLSL) -V --target-env vulkan1.2 -Ishaders $(@D)/color.comp -o $@

-include $(BUILD)/research/color/probe.d
