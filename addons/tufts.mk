ADDON_OBJECTS += $(BUILD)/engine/tufts.o
ADDON_SHADERS += $(addprefix $(BUILD)/shaders/,tufts.comp.spv tufts.vert.spv tufts.frag.spv)
ADDON_SHADERS += $(addprefix $(BUILD)/shaders/,tufts_alpine.vert.spv tufts_coverage.frag.spv tufts_alpine.frag.spv)

# Keep the lowland draw opaque. The alpine variant preserves either the
# winning axial depth or, without dual-source blending, that of the bed.
$(BUILD)/shaders/tufts_alpine.vert.spv: shaders/tufts.vert
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -DTUFT_ALPINE=1 -Ishaders --depfile $@.d $< -o $@
$(BUILD)/shaders/tufts_coverage.frag.spv: shaders/tufts.frag
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -DTUFT_DUAL=1 -Ishaders --depfile $@.d $< -o $@
$(BUILD)/shaders/tufts_alpine.frag.spv: shaders/tufts.frag
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -DTUFT_SINGLE=1 -Ishaders --depfile $@.d $< -o $@

.SECONDEXPANSION:
$(BUILD)/tufts: $(BUILD)/tests/tufts.o $$(RENDER) | $$(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
