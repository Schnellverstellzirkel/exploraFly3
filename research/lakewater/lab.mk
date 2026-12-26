# Optional renderer probes. Include after the main Makefile.
$(BUILD)/waterpatch: $(BUILD)/tests/waterpatch.o $(BUILD)/engine/waterfield.o $(BUILD)/engine/wavebalance.o $(BUILD)/engine/wateroptics.o $(WAVES) $(GPU) | $(FFT) $(BUILD)/shaders/land.comp.spv $(BUILD)/shaders/crests.vert.spv $(BUILD)/shaders/waterfield.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/watercost: $(BUILD)/tests/watercost.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/waterglint: $(BUILD)/research/lakewater/glint.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/waterstartup: $(BUILD)/research/lakewater/startup.o $(BUILD)/engine/wateroptics.o $(BUILD)/engine/spectrum.o $(BUILD)/engine/wavebalance.o
	$(CXX) $(LDFLAGS) $^ -o $@
