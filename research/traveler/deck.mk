include research/traveler/lab.mk
$(BUILD)/deck: $(BUILD)/research/traveler/deck.o $(TRAVELER) $(SKY) | $(TRAVELER_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/traveler/deck.d
$(BUILD)/deck-test: $(BUILD)/research/traveler/deck_test.o $(BUILD)/engine/traveler.o $(BUILD)/engine/approach_track.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
-include $(BUILD)/research/traveler/deck_test.d
