$(BUILD)/inspection: $(BUILD)/research/forest/inspection.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/forest/inspection.d
$(BUILD)/shoots: $(BUILD)/research/forest/shoots.o
	$(CXX) $(LDFLAGS) $^ -o $@
-include $(BUILD)/research/forest/shoots.d
