-include $(wildcard $(BUILD)/research/forest/*.d)

$(BUILD)/inspection: $(BUILD)/research/forest/inspection.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@

$(BUILD)/shoots: $(BUILD)/research/forest/shoots.o
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD)/forest-ground: $(BUILD)/research/forest/ground.o $(RENDER) | $(SHADERS) $(BUILD)/shaders/radiance.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@

$(BUILD)/forest-bank: $(BUILD)/research/forest/bank.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@

$(BUILD)/forest-sun: $(BUILD)/research/forest/sun.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@

$(BUILD)/forest-orbit: $(BUILD)/research/forest/orbit.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@

$(BUILD)/forest-sprays: $(BUILD)/research/forest/sprays.o $(BUILD)/engine/branches.o $(BUILD)/engine/branches_atlas.o
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD)/forest-branch-sun: $(BUILD)/research/forest/branch_sun.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
