$(BUILD)/listen: $(BUILD)/research/sound/listen.o $(BUILD)/engine/sound.o $(FLIGHT)
	$(CXX) $(LDFLAGS) $^ -o $@
-include $(BUILD)/research/sound/listen.d

$(BUILD)/sound-pass: $(BUILD)/research/sound/pass.o $(filter-out $(BUILD)/engine/game.o,$(GAME)) $(HOST) $(SOUND) $(RENDER) $(FLIGHT) | $(GAME_SHADERS) $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) $(SDL_LIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/sound/pass.d

$(BUILD)/piston: $(BUILD)/research/sound/piston.o $(addprefix $(BUILD)/engine/,sound.o approach_track.o height_mesh.o airfield_survey.o roadway.o)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
-include $(BUILD)/research/sound/piston.d
