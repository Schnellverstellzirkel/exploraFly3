# Olden 1 m canopy survey. See research/crowns.
ADDON_OBJECTS += $(BUILD)/engine/crowns.o
$(BUILD)/crowns: $(BUILD)/tests/crowns.o $(BUILD)/engine/crowns.o
	$(CXX) $(LDFLAGS) $^ -o $@
ADDON_OBJECTS += $(BUILD)/engine/crowns-pages.o
$(BUILD)/crowns-pages: $(BUILD)/tests/crowns-pages.o $(BUILD)/engine/crowns-pages.o $(BUILD)/engine/crowns.o $(BUILD)/engine/lanes.o $(BUILD)/engine/survey.o $(BUILD)/engine/gpu.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
