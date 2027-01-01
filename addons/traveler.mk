check: $(BUILD)/traveler-run-test.ok
$(BUILD)/traveler-run-test.ok: assets/kerrville.track assets/kerrville.ground.zst assets/kerrville.roads.zst
$(BUILD)/traveler-run-test: $(BUILD)/tests/traveler_run.o $(addprefix $(BUILD)/engine/,traveler_run.o traveler_seat.o traveler_gear.o traveler_flight.o approach_track.o height_mesh.o airfield_survey.o roadway.o)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
