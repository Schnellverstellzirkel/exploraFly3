$(BUILD)/strata: $(BUILD)/research/geology/strata.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/survey-relief: $(BUILD)/research/geology/terrain.o
	$(CXX) $(LDFLAGS) $^ -ltiff -o $@
$(BUILD)/relief-load: $(BUILD)/research/geology/load.o $(BUILD)/engine/heights.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/seasonal-check: $(BUILD)/research/geology/snowcheck.o $(BUILD)/engine/heights.o
	$(CXX) $(LDFLAGS) $^ -lzstd -ltiff -o $@
-include $(wildcard $(BUILD)/research/geology/*.d)
$(BUILD)/geology: $(BUILD)/tests/geology.o $(BUILD)/engine/material.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/geologycheck.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
