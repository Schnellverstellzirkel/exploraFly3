$(BUILD)/itinerary: $(BUILD)/tests/itinerary.o $(WIND) $(GROUND) $(FLIGHT)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/itinerary-preview: $(BUILD)/research/itinerary/preview.o $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(wildcard $(BUILD)/research/itinerary/*.d)
$(BUILD)/itinerary-search: $(BUILD)/research/itinerary/search.o $(WIND) $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/itinerary-bench: $(BUILD)/research/itinerary/bench.o $(WIND) $(GROUND) $(FLIGHT)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/itinerary-transition: $(BUILD)/research/itinerary/transition.o $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/itinerary-visibility: $(BUILD)/research/itinerary/visibility.o $(WIND) $(GROUND) $(FLIGHT)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
