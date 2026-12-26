$(BUILD)/flightdeck_split: $(BUILD)/research/flightdeck/split.o $(BUILD)/tests/flightdeck.o $(FLIGHTDECK_TEST_GPU) | $(FLIGHTDECK_TEST_SPV)
	$(CXX) $(LDFLAGS) -Wl,--wrap=vkCmdDispatch $^ $(LDLIBS) -lpng -o $@
$(BUILD)/flightdeck_scene: $(BUILD)/research/flightdeck/scene.o $(BUILD)/engine/flightdeck.o $(FLIGHTDECK_TEST_CPU) $(RENDER) | $(FLIGHTDECK_TEST_SPV) $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(wildcard $(BUILD)/research/flightdeck/*.d)
$(BUILD)/flightdeck_coverage: $(BUILD)/research/flightdeck/coverage.o $(BUILD)/engine/flightdecktype.o
	$(CXX) $(LDFLAGS) $^ -o $@
