BRANCH_LIB = $(BUILD)/engine/branches.o $(BUILD)/engine/branches_atlas.o
BRANCH_LAB = $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/png.o
$(BUILD)/branches: $(BUILD)/tests/branches.o $(BRANCH_LIB)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/branchesview: $(BUILD)/tests/branchesview.o $(BRANCH_LIB) $(BRANCH_LAB) | $(BUILD)/shaders/preview.vert.spv $(BUILD)/shaders/preview.frag.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -o $@
$(BUILD)/shaders/preview.%.spv: research/branches/preview.% shaders/branches.glsl shaders/botanics.glsl
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders --depfile $@.d $< -o $@
