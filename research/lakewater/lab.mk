# Optional renderer probes. Include after the main Makefile.
$(BUILD)/watercost: $(BUILD)/tests/watercost.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/waterglint: $(BUILD)/research/lakewater/glint.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/waterstartup: $(BUILD)/research/lakewater/startup.o $(BUILD)/engine/wateroptics.o $(BUILD)/engine/spectrum.o $(BUILD)/engine/wavebalance.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/waterplane: $(BUILD)/tests/statecheck-water.o $(BUILD)/engine/lakes.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
