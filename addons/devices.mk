DEVICES := $(BUILD)/engine/devices.o

.SECONDEXPANSION:
check: $(BUILD)/devices.ok
$(BUILD)/devices: $(BUILD)/tests/devices.o $(DEVICES) $$(FLIGHT)
	$(CXX) $(LDFLAGS) $^ $(SDL_LIBS) -o $@
$(BUILD)/devices_bench: $(BUILD)/tests/devices_bench.o $(DEVICES)
	$(CXX) $(LDFLAGS) -Wl,--wrap=_Znwm -Wl,--wrap=_Znam $^ $(SDL_LIBS) -o $@
$(BUILD)/devices_timing: $(BUILD)/tests/devices_timing.o $(DEVICES)
	$(CXX) $(LDFLAGS) $^ $(SDL_LIBS) -o $@
