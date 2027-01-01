$(BUILD)/optics-quality: $(BUILD)/research/optics/quality.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/optics/quality.d
$(BUILD)/shaders/radiance.comp.spv: research/optics/radiance.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders $< -o $@
$(BUILD)/optics-meter: $(BUILD)/research/optics/meter.o $(RENDER) | $(SHADERS) $(BUILD)/shaders/radiance.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/optics/meter.d
$(BUILD)/optics-photometry: $(BUILD)/research/optics/photometry.o $(RENDER) $(FLIGHT) | $(SHADERS) $(BUILD)/shaders/radiance.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/optics/photometry.d

$(BUILD)/sight: $(BUILD)/research/optics/sight.o $(RENDER) $(FLIGHT) | $(SHADERS) $(BUILD)/shaders/radiance.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/optics/sight.d

$(BUILD)/delivery-check: $(BUILD)/research/optics/delivery_check.o $(addprefix $(BUILD)/engine/,camera_pipeline.o optics.o frames.o) $(GPU) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
-include $(BUILD)/research/optics/delivery_check.d

$(BUILD)/guide-check: $(BUILD)/research/optics/guide_check.o $(GPU) | $(BUILD)/shaders/sensor_history.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
-include $(BUILD)/research/optics/guide_check.d

$(BUILD)/scan: $(BUILD)/research/optics/scan.o $(filter-out $(BUILD)/engine/game.o,$(GAME)) $(HOST) $(SOUND) $(RENDER) $(FLIGHT) | $(SHADERS) $(GAME_SHADERS) $(BUILD)/shaders/radiance.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) $(SDL_LIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/optics/scan.d

$(BUILD)/solar-check: $(BUILD)/research/optics/solar_check.o $(addprefix $(BUILD)/engine/,camera_pipeline.o optics.o frames.o) $(GPU) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
-include $(BUILD)/research/optics/solar_check.d

$(BUILD)/silhouette-check: $(BUILD)/research/optics/silhouettes.o $(addprefix $(BUILD)/engine/,camera_pipeline.o optics.o frames.o) $(GPU) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
-include $(BUILD)/research/optics/silhouettes.d
