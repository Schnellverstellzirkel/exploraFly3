-include $(wildcard $(BUILD)/research/ledge/*.d)
LEDGE_SHADERS := $(addprefix $(BUILD)/shaders/,terrain.vert.spv strips.vert.spv strips.comp.spv strips_end.comp.spv)
LEDGE_MAP := $(addprefix $(BUILD)/engine/,lakes.o resident_lakes.o survey.o crowns.o frames.o)
$(BUILD)/cliff-measure: $(BUILD)/research/ledge/measure.o $(RELIEF) $(CONTACT) $(PLANE) $(FLIGHT) $(GPU) $(LEDGE_MAP) | $(LEDGE_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@

$(BUILD)/cliff-pass: $(BUILD)/research/ledge/pass.o $(BUILD)/engine/journey.o $(BUILD)/engine/trace.o $(SOUND) $(RENDER) $(FLIGHT)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) $(SDL_LIBS) -lpng -lzstd -o $@

$(BUILD)/cliff-rays: $(BUILD)/research/ledge/rays.o $(GROUND) $(BUILD)/engine/patches.o $(BUILD)/engine/cliff_exposure.o $(BUILD)/engine/joint.o $(LEDGE_MAP) $(GPU)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
