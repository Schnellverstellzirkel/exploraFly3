HOST := $(BUILD)/engine/host.o
SDL_LIBS := -l:libSDL2-2.0.so.0
ADDON_SHADERS += $(BUILD)/shaders/print.native.comp.spv $(BUILD)/shaders/optics.native.comp.spv
$(BUILD)/shaders/%.native.comp.spv: shaders/%.comp shaders/present.glsl
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DFLY_NATIVE_BGRA --depfile $@.d $< -o $@

check: $(BUILD)/host.ok
$(BUILD)/optics_gpu: | $(BUILD)/shaders/optics.native.comp.spv
$(BUILD)/host: $(BUILD)/tests/host.o $(HOST) $(BUILD)/engine/frames.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/print.comp.spv $(BUILD)/shaders/print.native.comp.spv
	$(CXX) $(LDFLAGS) -Wl,--wrap=_Znwm -Wl,--wrap=_Znam -Wl,--wrap=vkCreateSwapchainKHR -Wl,--wrap=vkGetInstanceProcAddr $^ $(LDLIBS) $(SDL_LIBS) -o $@
