# Supply this file after the main Makefile.
$(BUILD)/surface-detail: $(BUILD)/research/geology/detail.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
