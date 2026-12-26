$(BUILD)/regional-height: $(BUILD)/tools/regional-height.o
	$(CXX) $(LDFLAGS) $^ -ltiff -o $@
$(BUILD)/regional-grid: $(BUILD)/tests/regional-grid.o $(BUILD)/engine/heights.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/regional-cover: $(BUILD)/tools/regional-cover.o $(BUILD)/engine/heights.o
	$(CXX) $(LDFLAGS) $^ -ltiff -lzstd -o $@
ADDON_OBJECTS += $(BUILD)/engine/regional.o
$(BUILD)/regional-grass: $(BUILD)/tools/regional-grass.o
	$(CXX) $(LDFLAGS) $^ -ljpeg -ltiff -lzstd -o $@
# JPEG 2000 is needed only for rebuilding the optional desert source data.
$(BUILD)/tools/regional-dunes.o: CPPFLAGS += -I.cache/regions/headers/usr/include
$(BUILD)/tools/regional-dunes.o: CXXFLAGS += -fno-math-errno
$(BUILD)/regional-dunes: $(BUILD)/tools/regional-dunes.o
	$(CXX) $(LDFLAGS) $^ -ltiff -l:libopenjp2.so.7 -o $@
