$(BUILD)/shaders/sightscheck.comp.spv: research/sights/sightscheck.comp shaders/sights.glsl
	@mkdir -p $(@D)
	$(GLSL) -V --target-env vulkan1.2 -Ishaders $< -o $@

$(BUILD)/sightsglass: $(BUILD)/tests/sightsglass.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/sightscheck.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(BUILD)/sights: $(BUILD)/tests/sights.o $(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@

SIGHT_SPV := $(addprefix $(BUILD)/shaders/,sky.comp.spv print.comp.spv wyvern.vert.spv cockpit.frag.spv glazing.vert.spv glazing.frag.spv)
$(BUILD)/sightsview: $(BUILD)/tests/sightsview.o $(PLANE) $(BUILD)/engine/frames.o $(BUILD)/engine/material.o $(SKY) $(AIR_LIGHT) | $(SIGHT_SPV) $(AIR_LIGHT_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@

# The A/B executable loads SPIR-V beside itself. Change only the optical
# source, leaving the shared shader and the build's native variant intact.
SIGHT_AB := $(BUILD)/sights-exterior
.PHONY: sights-probe sights-exterior
$(SIGHT_AB)/shaders/glazing.frag.spv: $(BUILD)/shaders/glazing.frag.spv research/sights/lab.mk
	@mkdir -p $(SIGHT_AB)/shaders
	@sed 's/sightReflection(reflect(-v,fn))/environment(reflect(-v,fn),.09)/' shaders/glazing.frag >$(SIGHT_AB)/glazing.frag
	@! cmp -s shaders/glazing.frag $(SIGHT_AB)/glazing.frag
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders $(SIGHT_AB)/glazing.frag -o $@

sights-probe: $(BUILD)/sightsview $(SIGHT_AB)/shaders/glazing.frag.spv
sights-exterior: $(BUILD)/sightsview $(BUILD)/wyvern-shot $(SIGHT_AB)/shaders/glazing.frag.spv
sights-probe sights-exterior:
	@for f in $(abspath $(BUILD))/shaders/*.spv; do \
	    test "$${f##*/}" = glazing.frag.spv || ln -sfn "$$f" $(SIGHT_AB)/shaders/; \
	done
	@cp $(filter-out %.spv,$^) $(SIGHT_AB)/
