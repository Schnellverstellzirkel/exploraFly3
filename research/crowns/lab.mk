CROWN_BAKE := $(BUILD)/research/crowns/detect.o $(GROUND) $(BUILD)/engine/survey.o $(BUILD)/engine/gpu.o
$(BUILD)/crown-bake: $(BUILD)/research/crowns/bake.o $(CROWN_BAKE) $(BUILD)/engine/lanes.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -ltiff -lzstd -o $@
$(BUILD)/crown-check: $(BUILD)/research/crowns/check.o $(CROWN_BAKE)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -ltiff -lzstd -o $@
-include $(wildcard $(BUILD)/research/crowns/*.d)
$(BUILD)/crown-load: $(BUILD)/research/crowns/load.o $(BUILD)/engine/crowns.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/crown-synthetic: $(BUILD)/research/crowns/synthetic.o $(CROWN_BAKE)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -ltiff -lzstd -o $@
$(BUILD)/crown-seams: $(BUILD)/research/crowns/seams.o $(CROWN_BAKE)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -ltiff -lzstd -o $@
$(BUILD)/crown-projection: $(BUILD)/research/crowns/projection.o $(GROUND) $(BUILD)/engine/crowns.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/crown-obstacles: $(BUILD)/research/crowns/obstacles.o $(GROUND) $(BUILD)/engine/crowns.o $(BUILD)/engine/lanes.o $(BUILD)/engine/gpu.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/crown-calibrate: $(BUILD)/research/crowns/calibrate.o $(CROWN_BAKE)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -ltiff -lzstd -o $@
CROWN_PAGES := $(CROWN_BAKE) $(BUILD)/engine/crowns.o $(BUILD)/engine/crowns-pages.o $(BUILD)/engine/lanes.o
$(BUILD)/crown-pages: $(BUILD)/research/crowns/pages.o $(CROWN_PAGES)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -ltiff -lzstd -o $@
