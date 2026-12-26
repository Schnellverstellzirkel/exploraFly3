# Immutable Kartverket / NVDB road and trail index. See research/lanes.
ADDON_OBJECTS += $(BUILD)/engine/lanes.o $(BUILD)/engine/lanes_bridge.o
$(BUILD)/lanes-check: $(BUILD)/tests/lanes-check.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/lanes.o | $(BUILD)/shaders/lanes-check.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/lanes-bridge: $(BUILD)/tests/lanes-bridge.o $(BUILD)/engine/lanes_bridge.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
