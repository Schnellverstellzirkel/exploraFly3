$(BUILD)/traveler-flight-test: $(BUILD)/tests/traveler_flight.o $(BUILD)/engine/traveler_flight.o $(BUILD)/engine/approach_track.o
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD)/traveler-gear-test: $(BUILD)/tests/traveler_gear.o $(addprefix $(BUILD)/engine/,traveler_gear.o traveler_flight.o approach_track.o height_mesh.o airfield_survey.o roadway.o)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
