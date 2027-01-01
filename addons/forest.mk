# One measured stem distribution for near meshes and distant canopy.
ADDON_OBJECTS += $(addprefix $(BUILD)/engine/,forest.o forest_pages.o forest_floor.o sprigs.o understorey.o ground_flora.o branches.o branches_atlas.o)
ADDON_SHADERS += $(addprefix $(BUILD)/shaders/,forest.vert.spv forest.frag.spv forest_floor.vert.spv forest_floor.frag.spv understorey.comp.spv understorey.vert.spv understorey.frag.spv plant_sun.vert.spv leaf_area.vert.spv leaf_area.frag.spv roots.vert.spv roots.frag.spv grove.vert.spv grove.frag.spv boughs.vert.spv boughs.frag.spv sprigs.comp.spv sprigs_emit.comp.spv sprigs.vert.spv sprigs.frag.spv land_foliage.comp.spv)

ADDON_SHADERS += $(addprefix $(BUILD)/shaders/,branch_shadow.vert.spv branch_shadow.frag.spv)
ADDON_SHADERS += $(BUILD)/shaders/forest_coverage.frag.spv
ADDON_SHADERS += $(BUILD)/shaders/forest_depth.comp.spv
$(BUILD)/shaders/forest_coverage.frag.spv: shaders/forest.frag
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -DCROWN_COVERAGE=1 -Ishaders --depfile $@.d $< -o $@

$(BUILD)/forest-pages: $(BUILD)/tests/forest_pages.o $(BUILD)/engine/forest_pages.o $(BUILD)/engine/crowns-pages.o $(BUILD)/engine/crowns.o $(BUILD)/engine/lanes.o $(BUILD)/engine/survey.o $(BUILD)/engine/gpu.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
check: $(BUILD)/forest-pages.ok
