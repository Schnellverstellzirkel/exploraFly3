# Explicit development targets. This fragment is never part of a normal build.
$(BUILD)/rhythm: $(BUILD)/tests/rhythm.o $(FLIGHT)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/rhythm-routes: $(BUILD)/research/rhythm/routes.o $(WIND) $(GROUND) $(FLIGHT)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
-include $(wildcard $(BUILD)/research/rhythm/*.d)

# Only CPU simulation and camera composition are needed from Journey.
RHYTHM_SCENE := $(addprefix $(BUILD)/engine/,journey.o aircraft.o trace.o sound.o)
$(RHYTHM_SCENE): CXXFLAGS += -ffunction-sections -fdata-sections
$(BUILD)/rhythm-continuity: $(BUILD)/research/rhythm/continuity.o $(RHYTHM_SCENE) $(WIND) $(GROUND) $(FLIGHT)
	$(CXX) $(LDFLAGS) -Wl,--gc-sections $^ -lzstd -o $@

$(BUILD)/rhythm-glasses: $(BUILD)/research/rhythm/glasses_flight.o $(WIND) $(GROUND) $(FLIGHT)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/pursuit: $(BUILD)/research/rhythm/pursuit.o $(FLIGHT)
	$(CXX) $(LDFLAGS) $^ -o $@
