# Add after Makefile.
$(BUILD)/wall-pass: $(BUILD)/research/geology/wall_pass.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/geology/wall_pass.d

$(BUILD)/strata-check: $(BUILD)/research/geology/cache_check.o $(BUILD)/engine/strata_cache.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/frames.o $(GROUND) $(BUILD)/engine/lakes.o | $(BUILD)/shaders/strata_cache.comp.spv $(BUILD)/shaders/strata_check.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
-include $(BUILD)/research/geology/cache_check.d
