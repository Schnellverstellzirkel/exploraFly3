TRAVELER := $(addprefix $(BUILD)/engine/,frames.o optics.o camera_pipeline.o approach.o traveler.o)
TRAVELER_SHADERS := $(SHADERS) $(addprefix $(BUILD)/shaders/,approach.comp.spv airfield_props.vert.spv airfield_props.frag.spv traveler.vert.spv traveler.frag.spv)
$(BUILD)/traveler-probe: $(BUILD)/research/traveler/preview.o $(TRAVELER) $(SKY) | $(TRAVELER_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/traveler/preview.d

$(BUILD)/traveler-timing: $(BUILD)/research/traveler/timing.o $(BUILD)/engine/telemetry.o $(TRAVELER) $(SKY) | $(TRAVELER_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/traveler/timing.d
