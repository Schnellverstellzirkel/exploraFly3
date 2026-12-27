$(BUILD)/pilot-shot: $(BUILD)/tests/pilot-shot.o $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/pilot-motion: $(BUILD)/tests/pilot-motion.o $(BUILD)/engine/aviator.o $(BUILD)/engine/loft.o $(GPU) | $(BUILD)/shaders/pilot-check.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/pilot-cost: $(BUILD)/tests/pilot-cost.o $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/tests/pilot-cost.d $(BUILD)/tests/pilot-shot.d $(BUILD)/tests/pilot-motion.d
$(BUILD)/pilot-build: $(BUILD)/tests/pilot-build.o $(BUILD)/engine/aviator.o $(BUILD)/engine/loft.o
	$(CXX) $(LDFLAGS) $^ -o $@
-include $(BUILD)/tests/pilot-build.d $(BUILD)/tests/pilot.d
