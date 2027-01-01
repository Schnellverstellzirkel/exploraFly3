$(BUILD)/traveler-seat-test: $(BUILD)/research/traveler/seat.o $(addprefix $(BUILD)/engine/,traveler_seat.o traveler_gear.o traveler_flight.o approach_track.o traveler.o height_mesh.o airfield_survey.o roadway.o)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
-include $(BUILD)/research/traveler/seat.d
