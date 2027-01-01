# Optional laboratory, invoked with -f Makefile -f research/branches/atlas/lab.mk
ATLASLAB := research/branches/atlas
ATLASOBJECTS := $(BUILD)/$(ATLASLAB)/check.o $(addprefix $(BUILD)/engine/,branches.o branches_atlas.o bough_atlas.o gpu.o pass.o png.o)
ATLASPROJECT := $(addprefix $(BUILD)/shaders/,bough_atlas.vert.spv bough_atlas.frag.spv bough_atlas.comp.spv)
ATLASVIEWS := $(addprefix $(BUILD)/shaders/,bough_atlas_preview.vert.spv bough_atlas_preview.frag.spv)
$(BUILD)/shaders/bough_atlas_preview.%.spv: $(ATLASLAB)/bough_atlas_preview.%
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders --depfile $@.d $< -o $@
$(BUILD)/boughcheck: $(ATLASOBJECTS) | $(ATLASPROJECT) $(ATLASVIEWS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -o $@
$(BUILD)/crown-flight: $(BUILD)/$(ATLASLAB)/approach.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/crown-pigment: $(BUILD)/$(ATLASLAB)/pigment.o
	$(CXX) $(LDFLAGS) $^ -ltiff -lzstd -o $@
-include $(BUILD)/$(ATLASLAB)/pigment.d
-include $(BUILD)/$(ATLASLAB)/check.d $(BUILD)/$(ATLASLAB)/approach.d
