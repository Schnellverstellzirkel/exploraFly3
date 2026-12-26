# Private numerical tests. Load after the main makefile.
$(BUILD)/statecheck: $(BUILD)/tests/statecheck.o $(FLIGHT) $(GROUND) $(BUILD)/engine/patches.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/statecheck-water: $(BUILD)/tests/statecheck-water.o $(BUILD)/engine/lakes.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/statecheck-terrain: $(BUILD)/tests/statecheck-terrain.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
