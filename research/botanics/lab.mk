$(BUILD)/botanics-local: $(BUILD)/research/botanics/local.o
	$(CXX) $(LDFLAGS) $^ -ltiff -o $@
$(BUILD)/shaders/botanicstime%.comp.spv: shaders/botanicstime.comp shaders/botanics.glsl
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DBOTANICS_STAGE=$* $< -o $@
$(BUILD)/shaders/botanicscheck.comp.spv: shaders/botanics.glsl
$(BUILD)/botanics: $(BUILD)/tests/botanics.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/frames.o | $(BUILD)/shaders/botanicscheck.comp.spv $(foreach n,0 1 2 3 4,$(BUILD)/shaders/botanicstime$(n).comp.spv)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/shaders/botanicslod.%.spv: research/botanics/lod.% shaders/branches.glsl shaders/botanics.glsl
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders $< -o $@
$(BUILD)/botanicslod: $(BUILD)/tests/botanicslod.o $(BUILD)/engine/branches.o $(BUILD)/engine/branches_atlas.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/botanicslod.vert.spv $(BUILD)/shaders/botanicslod.frag.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
