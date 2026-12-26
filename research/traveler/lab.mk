TRAVELER := $(addprefix $(BUILD)/engine/,frames.o optics.o camera_pipeline.o approach.o traveler.o)
$(BUILD)/traveler-probe: $(BUILD)/research/traveler/preview.o $(TRAVELER) $(SKY) | $(SHADERS) $(addprefix $(BUILD)/shaders/,approach.comp.spv airfield_props.vert.spv airfield_props.frag.spv traveler.vert.spv traveler.frag.spv)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/traveler/preview.d
