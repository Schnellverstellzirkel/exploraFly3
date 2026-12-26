$(BUILD)/inspection: $(BUILD)/research/forest/inspection.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/forest/inspection.d
