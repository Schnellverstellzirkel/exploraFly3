# Explicit extra makefile for offline testing. The normal game build is unchanged.
$(BUILD)/bank-terrain: $(BUILD)/research/bankview/terrain.o
	$(CXX) $(LDFLAGS) $^ -ltiff -o $@
$(BUILD)/bank-cover: $(BUILD)/research/bankview/cover.o $(BUILD)/engine/heights.o
	$(CXX) $(LDFLAGS) $^ -ltiff -lzstd -o $@
-include $(wildcard $(BUILD)/research/bankview/*.d)
$(BUILD)/bank-depth: $(BUILD)/research/bankview/depth.o $(RELIEF) $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/frames.o | $(BUILD)/shaders/terrain.vert.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/ridge.so: research/bankview/ridge.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -fPIC -shared $< -o $@
$(BUILD)/bank-view: $(BUILD)/research/bankview/view.o $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
