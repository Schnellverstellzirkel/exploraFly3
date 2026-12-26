ADDON_OBJECTS += $(BUILD)/engine/optics.o
ADDON_SHADERS += $(BUILD)/shaders/optics.comp.spv $(BUILD)/shaders/optics_meter.comp.spv
check: $(BUILD)/optics.ok
$(BUILD)/optics: $(BUILD)/tests/optics.o $(BUILD)/engine/optics.o $(GPU)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
check: $(BUILD)/optics_gpu.ok
$(BUILD)/optics_gpu: $(BUILD)/tests/optics_gpu.o $(BUILD)/engine/optics.o $(GPU) | $(BUILD)/shaders/optics.comp.spv $(BUILD)/shaders/optics_meter.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
