# Supply this file after the main Makefile.
$(BUILD)/uplands-probe: $(BUILD)/research/uplands/probe.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@

$(BUILD)/cascades: $(BUILD)/research/uplands/cascades.o $(BUILD)/engine/heights.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@

-include $(wildcard $(BUILD)/research/uplands/*.d)

$(BUILD)/uplands-mapping: $(BUILD)/research/uplands/mapping.o $(BUILD)/engine/regional.o $(BUILD)/engine/survey.o $(BUILD)/engine/gpu.o
	$(CXX) $(LDFLAGS) -Wl,--wrap=vkCreateImage $^ $(LDLIBS) -lzstd -o $@
