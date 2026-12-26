# Olden 1 m canopy survey. See research/crowns.
ADDON_OBJECTS += $(BUILD)/engine/crowns.o
$(BUILD)/crowns: $(BUILD)/tests/crowns.o $(BUILD)/engine/crowns.o
	$(CXX) $(LDFLAGS) $^ -o $@
