$(BUILD)/pilot: $(BUILD)/tests/pilot.o $(BUILD)/engine/aviator.o $(BUILD)/engine/loft.o
	$(CXX) $(LDFLAGS) $^ -o $@
