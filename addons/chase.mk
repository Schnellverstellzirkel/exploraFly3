check: $(BUILD)/chase.ok
$(BUILD)/chase: $(BUILD)/tests/chase.o
	$(CXX) $(LDFLAGS) $^ -o $@
