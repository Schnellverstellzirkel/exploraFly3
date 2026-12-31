$(BUILD)/wyvern-study: $(BUILD)/research/wyvernlight/study.o $(filter-out $(BUILD)/engine/game.o,$(GAME)) $(HOST) $(SOUND) $(RENDER) $(FLIGHT)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) $(SDL_LIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/wyvernlight/study.d
