-include $(wildcard $(BUILD)/research/outcrop/*.d)

$(BUILD)/outcrop-scan: $(BUILD)/research/outcrop/scan.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
