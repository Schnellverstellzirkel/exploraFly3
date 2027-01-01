$(BUILD)/wingmist-flight: $(BUILD)/research/wingmist/flight.o $(filter-out $(BUILD)/engine/game.o,$(GAME)) $(HOST) $(SOUND) $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) $(SDL_LIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/wingmist/flight.d
