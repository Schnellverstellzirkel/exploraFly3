FLIGHTDECK_TEST_CPU := $(addprefix $(BUILD)/engine/,flightdecktype.o flightdecklayout.o telemetry.o)
FLIGHTDECK_TEST_GPU := $(addprefix $(BUILD)/engine/,flightdeck.o frames.o png.o) $(FLIGHTDECK_TEST_CPU) $(GPU)
FLIGHTDECK_TEST_SPV := $(addprefix $(BUILD)/shaders/,flightdeck.comp.spv flightdeck.native.comp.spv flightdeckbackdrop.comp.spv flightdeckbackdrop.native.comp.spv)
check: $(BUILD)/flightdeck_cpu.ok $(BUILD)/flightdeck.ok
$(BUILD)/flightdeck_cpu: $(BUILD)/tests/flightdeck_cpu.o $(FLIGHTDECK_TEST_CPU)
	$(CXX) $(LDFLAGS) -Wl,--wrap=_Znwm -Wl,--wrap=_Znam $^ -o $@
$(BUILD)/flightdeck: $(BUILD)/tests/flightdeck.o $(FLIGHTDECK_TEST_GPU) | $(FLIGHTDECK_TEST_SPV)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -o $@
$(BUILD)/shaders/flightdeckbackdrop.comp.spv: research/flightdeck/backdrop.comp shaders/present.glsl
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders $< -o $@
$(BUILD)/shaders/flightdeckbackdrop.native.comp.spv: research/flightdeck/backdrop.comp shaders/present.glsl
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DFLY_NATIVE_BGRA $< -o $@
