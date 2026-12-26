$(BUILD)/botanics-local: $(BUILD)/research/botanics/local.o
	$(CXX) $(LDFLAGS) $^ -ltiff -o $@
$(BUILD)/shaders/botanicstime%.comp.spv: shaders/botanicstime.comp shaders/botanics.glsl
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DBOTANICS_STAGE=$* $< -o $@
$(BUILD)/shaders/botanicscheck.comp.spv: shaders/botanics.glsl
$(BUILD)/botanics: $(BUILD)/tests/botanics.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/frames.o | $(BUILD)/shaders/botanicscheck.comp.spv $(foreach n,0 1 2 3 4 5 6 7,$(BUILD)/shaders/botanicstime$(n).comp.spv)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/shaders/botanicslod%.vert.spv: research/botanics/lod.vert shaders/branches.glsl shaders/botanics.glsl
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DBOTANICS_RAY=$* $< -o $@
$(BUILD)/shaders/botanicslod%.frag.spv: research/botanics/lod.frag shaders/branches.glsl
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DBOTANICS_RAY=$* $< -o $@
$(BUILD)/botanicslod: $(BUILD)/tests/botanicslod.o $(BUILD)/engine/branches.o $(BUILD)/engine/branches_atlas.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(foreach n,0 1 2 3,$(BUILD)/shaders/botanicslod$(n).vert.spv $(BUILD)/shaders/botanicslod$(n).frag.spv)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
