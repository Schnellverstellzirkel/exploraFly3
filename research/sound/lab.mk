$(BUILD)/listen: $(BUILD)/research/sound/listen.o $(BUILD)/engine/sound.o $(FLIGHT)
	$(CXX) $(LDFLAGS) $^ -o $@
-include $(BUILD)/research/sound/listen.d
