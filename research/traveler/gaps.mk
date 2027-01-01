$(BUILD)/survey-gaps: $(BUILD)/research/traveler/gaps.o $(addprefix $(BUILD)/engine/,traveler.o approach_track.o airfield_survey.o height_mesh.o)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
-include $(BUILD)/research/traveler/gaps.d
