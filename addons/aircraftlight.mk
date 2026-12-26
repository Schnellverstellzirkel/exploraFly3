AIR_LIGHT := $(BUILD)/engine/aircraftlight.o
AIR_LIGHT_SHADERS := $(BUILD)/shaders/aircraftlight.comp.spv $(BUILD)/shaders/aircraftlight_project.comp.spv
ADDON_OBJECTS += $(AIR_LIGHT)
ADDON_SHADERS += $(AIR_LIGHT_SHADERS)

.SECONDEXPANSION:
$(BUILD)/aircraftlight: $(BUILD)/tests/aircraftlight.o $(AIR_LIGHT) $$(PLANE) $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/frames.o | $(AIR_LIGHT_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

# Explicit offline tool. Shader compilation alone never requires a live GPU.
$(BUILD)/pack-aircraftlight: $(BUILD)/research/aircraftlight/pack.o $(AIR_LIGHT) $$(PLANE) $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/frames.o | $(AIR_LIGHT_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
-include $(BUILD)/research/aircraftlight/pack.d
