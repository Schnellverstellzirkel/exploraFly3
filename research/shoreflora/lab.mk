$(BUILD)/shoreflora-probe: $(BUILD)/research/shoreflora/probe.o $(GROUND) $(BUILD)/engine/survey.o $(BUILD)/engine/gpu.o $(BUILD)/engine/lakes.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
-include $(wildcard $(BUILD)/research/shoreflora/*.d)

$(BUILD)/shoreflora-lab.cpp: engine/renderer.cpp research/shoreflora/stage.py
	@mkdir -p $(@D)
	python3 research/shoreflora/stage.py $@
$(BUILD)/shoreflora-lab.o: $(BUILD)/shoreflora-lab.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
-include $(BUILD)/shoreflora-lab.d
$(BUILD)/shoreflora-lab: $(BUILD)/research/shoreflora/lab.o $(BUILD)/shoreflora-lab.o $(filter-out $(BUILD)/engine/renderer.o,$(RENDER)) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/shoreflora-places: $(BUILD)/research/shoreflora/places.o $(GROUND) $(BUILD)/engine/survey.o $(BUILD)/engine/gpu.o $(BUILD)/engine/lakes.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/shoreflora-bushes: $(BUILD)/research/shoreflora/bushes.o $(BUILD)/engine/shoreflora_bush.o $(BUILD)/engine/branches_atlas.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/shoreflora-bounce: $(BUILD)/research/shoreflora/bounce.o $(BUILD)/engine/shoreflora_mesh.o
	$(CXX) $(LDFLAGS) $^ -o $@
