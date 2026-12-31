$(BUILD)/traveler-flight-test: $(BUILD)/tests/traveler_flight.o $(BUILD)/engine/traveler_flight.o $(BUILD)/engine/approach_track.o
	$(CXX) $(LDFLAGS) $^ -o $@
