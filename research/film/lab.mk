# Isolated offline capture and fidelity checks. Include after the main Makefile.
$(BUILD)/film: $(BUILD)/tests/film.o $(BUILD)/engine/film.o $(BUILD)/engine/sound.o $(FLIGHT) $(RENDER) | $(SHADERS) $(BUILD)/shaders/film.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/filmtest: $(BUILD)/tests/filmtest.o $(BUILD)/engine/film.o $(BUILD)/engine/sound.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/filmcolor: $(BUILD)/tests/filmcolor.o $(BUILD)/engine/frames.o $(GPU) | $(BUILD)/shaders/film.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
