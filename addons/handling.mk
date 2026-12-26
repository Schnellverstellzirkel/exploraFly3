.SECONDEXPANSION:
check: $(BUILD)/handling_keys.ok
$(BUILD)/handling_keys: $(BUILD)/tests/handling_keys.o $$(FLIGHT) $$(WIND) $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/handling_probe: $(BUILD)/research/handling/probe.o $$(FLIGHT)
	$(CXX) $(LDFLAGS) $^ -o $@
-include $(wildcard $(BUILD)/research/handling/*.d)
