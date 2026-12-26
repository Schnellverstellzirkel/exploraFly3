$(BUILD)/telemetry: $(BUILD)/tests/telemetry.o $(BUILD)/engine/telemetry.o
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD)/telemetry-cost: $(BUILD)/research/telemetry/cost.o $(BUILD)/engine/telemetry.o
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD)/telemetry-traffic: $(BUILD)/research/telemetry/traffic.o $(BUILD)/engine/telemetry.o
	$(CXX) $(LDFLAGS) -Wl,--wrap=memmove $^ -o $@

-include $(wildcard $(BUILD)/research/telemetry/*.d)
