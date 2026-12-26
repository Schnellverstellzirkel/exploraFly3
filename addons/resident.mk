ADDON_OBJECTS += $(BUILD)/engine/resident_lakes.o
ADDON_OBJECTS += $(BUILD)/engine/resident_resize.o
$(BUILD)/resident-heights: $(BUILD)/tests/resident_heights.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
