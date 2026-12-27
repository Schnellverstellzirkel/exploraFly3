$(BUILD)/flight-cameras: $(BUILD)/research/engine/cameras.o $(filter-out $(BUILD)/engine/game.o,$(GAME)) $(HOST) $(SOUND) $(RENDER) $(FLIGHT) | $(GAME_SHADERS) $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) $(SDL_LIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/engine/cameras.d

$(BUILD)/chart-flight: $(BUILD)/research/engine/chart-flight.o $(filter-out $(BUILD)/engine/game.o,$(GAME)) $(HOST) $(SOUND) $(RENDER) $(FLIGHT) | $(GAME_SHADERS) $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) $(SDL_LIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/engine/chart-flight.d

$(BUILD)/habitat: $(BUILD)/research/engine/habitat.o $(filter-out $(BUILD)/engine/game.o,$(GAME)) $(HOST) $(SOUND) $(RENDER) $(FLIGHT) | $(GAME_SHADERS) $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) $(SDL_LIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/engine/habitat.d

$(BUILD)/sky-tilt: $(BUILD)/research/engine/sky-tilt.o $(GPU) $(BUILD)/engine/sky.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
-include $(BUILD)/research/engine/sky-tilt.d

$(BUILD)/glass: $(BUILD)/research/engine/glass.o $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/engine/glass.d
