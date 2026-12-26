check: $(BUILD)/skycheck.ok
$(BUILD)/skycheck: $(BUILD)/tests/skycheck.o $(GPU) $(BUILD)/engine/sky.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
