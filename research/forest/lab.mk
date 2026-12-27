$(BUILD)/inspection: $(BUILD)/research/forest/inspection.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/forest/inspection.d
$(BUILD)/shoots: $(BUILD)/research/forest/shoots.o
	$(CXX) $(LDFLAGS) $^ -o $@
-include $(BUILD)/research/forest/shoots.d

$(BUILD)/forest-ground: $(BUILD)/research/forest/ground.o $(RENDER) | $(SHADERS) $(BUILD)/shaders/radiance.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/forest/ground.d

$(BUILD)/forest-bank: $(BUILD)/research/forest/bank.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
