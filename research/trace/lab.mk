# Private test targets. Include after the project Makefile.
TRACE_FLIGHT := $(BUILD)/engine/trace.o $(FLIGHT)
$(BUILD)/trace: $(BUILD)/tests/trace.o $(TRACE_FLIGHT)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/trace-cost: $(BUILD)/tests/trace-cost.o $(TRACE_FLIGHT) $(WIND) $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/trace-allocation: $(BUILD)/research/trace/allocation.o $(TRACE_FLIGHT)
	$(CXX) $(LDFLAGS) $^ -Wl,--wrap=_Znwm,--wrap=_Znam -o $@
-include $(wildcard $(BUILD)/research/trace/*.d)
TRACE_JOURNEY := $(addprefix $(BUILD)/research/trace/,journey.o aircraft.o sound.o)
$(TRACE_JOURNEY): $(BUILD)/research/trace/%.o: engine/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
$(BUILD)/trace-journey: $(BUILD)/tests/trace-journey.o $(TRACE_JOURNEY) $(TRACE_FLIGHT) $(WIND) $(GROUND) $(CONTACT) $(PLANE)
	$(CXX) $(LDFLAGS) -Wl,--gc-sections $^ -lzstd -o $@
$(BUILD)/pilot-glances: $(BUILD)/research/rhythm/pilot.o $(TRACE_JOURNEY) $(TRACE_FLIGHT) $(WIND) $(GROUND) $(CONTACT) $(PLANE)
	$(CXX) $(LDFLAGS) -Wl,--gc-sections $^ -lzstd -o $@
-include $(BUILD)/research/rhythm/pilot.d
$(BUILD)/wearable: $(BUILD)/research/rhythm/wearable.o $(TRACE_JOURNEY) $(TRACE_FLIGHT) $(WIND) $(GROUND) $(CONTACT) $(PLANE)
	$(CXX) $(LDFLAGS) -Wl,--gc-sections $^ -lzstd -o $@
-include $(BUILD)/research/rhythm/wearable.d
