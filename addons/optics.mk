ADDON_OBJECTS += $(BUILD)/engine/optics.o $(BUILD)/engine/camera_pipeline.o
$(BUILD)/shaders/sensor_history.comp.spv: shaders/optics.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DHISTORY_ONLY -DSENSOR_HISTORY --depfile $@.d $< -o $@
$(BUILD)/shaders/resolved.comp.spv: shaders/optics.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DHISTORY_ONLY --depfile $@.d $< -o $@
ADDON_SHADERS += $(BUILD)/shaders/resolved.comp.spv $(BUILD)/shaders/sensor_history.comp.spv $(BUILD)/shaders/glasses.comp.spv $(BUILD)/shaders/optics_bloom.comp.spv $(BUILD)/shaders/playback.comp.spv $(BUILD)/shaders/playback.native.comp.spv
ADDON_SHADERS += $(BUILD)/shaders/optics.comp.spv $(BUILD)/shaders/optics_meter.comp.spv
ADDON_SHADERS += $(BUILD)/shaders/optics_veil.comp.spv
ADDON_SHADERS += $(BUILD)/shaders/glasses.native.comp.spv
check: $(BUILD)/optics.ok
$(BUILD)/optics: $(BUILD)/tests/optics.o $(BUILD)/engine/optics.o $(GPU)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
check: $(BUILD)/optics_gpu.ok
$(BUILD)/optics_gpu: $(BUILD)/tests/optics_gpu.o $(BUILD)/engine/optics.o $(GPU) | $(BUILD)/shaders/resolved.comp.spv $(BUILD)/shaders/sensor_history.comp.spv $(BUILD)/shaders/optics.comp.spv $(BUILD)/shaders/optics_meter.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
