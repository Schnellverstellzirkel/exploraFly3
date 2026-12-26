$(BUILD)/cockpit-profile: $(BUILD)/research/cockpit/profile.o $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) -Wl,--wrap=vkCmdDrawIndexed,--wrap=vkCmdBindPipeline $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/cockpit-coverage: $(BUILD)/research/cockpit/coverage.o
	$(CXX) $(LDFLAGS) $^ -o $@
-include $(wildcard $(BUILD)/research/cockpit/*.d)
$(BUILD)/cockpit-filter: $(BUILD)/research/cockpit/filter.o $(BUILD)/engine/cockpit_faces.o $(BUILD)/engine/lettering.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/cockpit-bounce: $(BUILD)/research/cockpit/bounce.o $(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/cockpit-clearance: $(BUILD)/research/cockpit/clearance.o $(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/cockpit-lamps: $(BUILD)/research/cockpit/lamps.o $(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/shaders/indicators.comp.spv: research/cockpit/indicators.comp shaders/cockpit_scales.inc shaders/cockpit_dials.glsl shaders/cockpit_print.glsl shaders/lettering.glsl
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders $< -o $@
$(BUILD)/cockpit-indicators: $(BUILD)/research/cockpit/indicators.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/indicators.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/cockpit-fixtures: $(BUILD)/research/cockpit/fixtures.o $(filter-out $(BUILD)/engine/cockpit.o,$(PLANE))
	$(CXX) $(LDFLAGS) $^ -o $@
COCKPIT_VARIANTS := legacy flat principal mips dials print crystal paint lamps reflection lighting
.PHONY: cockpit-lab
cockpit-lab: $(BUILD)/cockpit-profile $(addprefix $(BUILD)/shaders/cockpit-,$(addsuffix .frag.spv,$(COCKPIT_VARIANTS)))
$(BUILD)/shaders/cockpit-%.frag.spv: research/cockpit/variants.py $(BUILD)/shaders/cockpit.frag.spv $(BUILD)/shaders/panel.frag.spv
	@mkdir -p $(@D)
	@python3 $< $* $(@:.spv=)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders $(@:.spv=) -o $@

COCKPIT_STAGE := stagegate vcloud stageprofile stagetight
COCKPIT_EXTRA := $(COCKPIT_STAGE) cast
.PHONY: cockpit-stage
cockpit-stage: $(BUILD)/cockpit-profile $(addprefix $(BUILD)/shaders/cockpit-,$(addsuffix .frag.spv,$(COCKPIT_EXTRA))) $(addprefix $(BUILD)/shaders/cockpit-,$(addsuffix .vert.spv,$(COCKPIT_STAGE)))
$(BUILD)/shaders/cockpit-%.vert.spv: research/cockpit/variants.py research/cockpit/penumbra.glsl $(BUILD)/shaders/wyvern.vert.spv $(BUILD)/shaders/cockpit.frag.spv
	@mkdir -p $(@D)
	@python3 $< $* $(@:.spv=)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders $(@:.spv=) -o $@
$(BUILD)/cockpit-magnify: $(BUILD)/research/cockpit/magnify.o $(BUILD)/engine/lettering.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/shaders/dial-print.comp.spv: research/cockpit/print.comp shaders/cockpit_scales.inc shaders/cockpit_dials.glsl shaders/cockpit_print.glsl shaders/lettering.glsl
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders $< -o $@
$(BUILD)/cockpit-print: $(BUILD)/research/cockpit/print.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/lettering.o | $(BUILD)/shaders/dial-print.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/cockpit-metrics: $(BUILD)/research/cockpit/metrics.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/panel.vert.spv $(BUILD)/shaders/panel.frag.spv
	$(CXX) $(LDFLAGS) -Wl,--wrap=vkCreateDevice,--wrap=vkCreateGraphicsPipelines $^ $(LDLIBS) -o $@
