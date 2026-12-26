ADDON_OBJECTS += $(BUILD)/engine/wateroptics.o
check: $(BUILD)/wateroptics.ok
$(BUILD)/wateroptics: $(BUILD)/tests/wateroptics.o $(BUILD)/engine/wateroptics.o
	$(CXX) $(LDFLAGS) $^ -o $@

ADDON_OBJECTS += $(BUILD)/engine/waterfield.o $(BUILD)/engine/wavebalance.o
ADDON_SHADERS += $(BUILD)/shaders/waterfield.comp.spv
check: $(BUILD)/waterfield.ok $(BUILD)/wavebalance.ok
$(BUILD)/waterfield: $(BUILD)/tests/waterfield.o $(BUILD)/engine/waterfield.o $(BUILD)/engine/wateroptics.o $(GPU) | $(BUILD)/shaders/waterfield.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/waterfieldaudit: $(BUILD)/tests/waterfieldaudit.o $(BUILD)/engine/waterfield.o $(BUILD)/engine/wateroptics.o $(BUILD)/engine/frames.o $(BUILD)/engine/lakes.o $(GROUND) $(GPU) | $(BUILD)/shaders/waterfield.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/waterfield $(BUILD)/waterfieldaudit: $(BUILD)/engine/wavebalance.o $(BUILD)/engine/spectrum.o
$(BUILD)/wavebalance: $(BUILD)/tests/wavebalance.o $(BUILD)/engine/wavebalance.o $(BUILD)/engine/spectrum.o
	$(CXX) $(LDFLAGS) $^ -o $@

# Keep tests ABI-compatible with the current land shader.
$(BUILD)/waterpatch: $(BUILD)/tests/waterpatch.o $(BUILD)/engine/waterfield.o $(BUILD)/engine/wavebalance.o $(BUILD)/engine/wateroptics.o $(WAVES) $(GPU) | $(FFT) $(BUILD)/shaders/land.comp.spv $(BUILD)/shaders/mirror.comp.spv $(BUILD)/shaders/crests.vert.spv $(BUILD)/shaders/waterfield.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
