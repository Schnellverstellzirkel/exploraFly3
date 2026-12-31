# Supply this file after the main Makefile.
$(BUILD)/uplands-probe: $(BUILD)/research/uplands/probe.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@

$(BUILD)/cascades: $(BUILD)/research/uplands/cascades.o $(BUILD)/engine/heights.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@

-include $(wildcard $(BUILD)/research/uplands/*.d)
