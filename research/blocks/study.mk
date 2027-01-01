# Optional material study. Use with -f Makefile -f research/blocks/study.mk
$(BUILD)/blocks: $(BUILD)/research/blocks/study.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
