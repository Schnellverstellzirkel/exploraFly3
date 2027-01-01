# Add after Makefile.
$(BUILD)/wall-pass: $(BUILD)/research/geology/wall_pass.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/geology/wall_pass.d
