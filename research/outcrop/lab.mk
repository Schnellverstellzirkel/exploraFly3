-include $(wildcard $(BUILD)/research/outcrop/*.d)

$(BUILD)/shaders/outcrop-check.comp.spv: research/outcrop/check.comp
	@mkdir -p $(@D)
	$(GLSL) -V --target-env vulkan1.2 -Ishaders --depfile $@.d $< -o $@

$(BUILD)/outcrop-scan: $(BUILD)/engine/png.o | $(BUILD)/shaders/outcrop-check.comp.spv

$(BUILD)/outcrop-scan: $(BUILD)/research/outcrop/scan.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@

$(BUILD)/outcrop-section: $(BUILD)/research/outcrop/section.o $(BUILD)/engine/joint.o
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD)/ridge-cost: $(BUILD)/research/outcrop/ridge_cost.o $(RELIEF) $(GPU) $(addprefix $(BUILD)/engine/,lakes.o resident_lakes.o survey.o crowns.o frames.o) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@

$(BUILD)/shaders/ridge-pass.comp.spv: research/outcrop/receiver.comp
	@mkdir -p $(@D)
	$(GLSL) -V --target-env vulkan1.2 -Ishaders --depfile $@.d $< -o $@

$(BUILD)/ridge-pass: $(BUILD)/research/outcrop/receiver.o $(RELIEF) $(GPU) $(addprefix $(BUILD)/engine/,lakes.o resident_lakes.o survey.o crowns.o frames.o) | $(BUILD)/shaders/ridge-pass.comp.spv $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@

$(BUILD)/telephoto: $(BUILD)/research/outcrop/telephoto.o $(RELIEF) $(GPU) $(addprefix $(BUILD)/engine/,lakes.o resident_lakes.o survey.o crowns.o frames.o) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@

$(BUILD)/rock-profile: $(BUILD)/research/outcrop/profile.o $(GROUND) $(BUILD)/engine/cliff_exposure.o $(BUILD)/engine/joint.o $(addprefix $(BUILD)/engine/,lakes.o resident_lakes.o survey.o crowns.o frames.o) $(GPU)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
