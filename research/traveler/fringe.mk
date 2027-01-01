$(BUILD)/survey-fringe: $(BUILD)/research/traveler/fringe.o $(BUILD)/engine/traveler.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
-include $(BUILD)/research/traveler/fringe.d
