# Supply this file after the main Makefile.
$(BUILD)/surface-detail: $(BUILD)/research/geology/detail.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@

$(BUILD)/band-grid: $(BUILD)/research/geology/band_grid.o $(BUILD)/engine/lakes.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
-include $(BUILD)/research/geology/band_grid.d
