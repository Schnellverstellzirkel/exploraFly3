TRAVELER := $(addprefix $(BUILD)/engine/,frames.o optics.o camera_pipeline.o approach.o)
$(BUILD)/traveler-probe: $(BUILD)/research/traveler/preview.o $(TRAVELER) $(SKY) | $(SHADERS) $(BUILD)/shaders/approach.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -o $@
-include $(BUILD)/research/traveler/preview.d
