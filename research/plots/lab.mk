# Include after the main makefile for private experiments.
-include $(wildcard $(BUILD)/research/plots/*.d)
$(BUILD)/plots-registration: $(BUILD)/research/plots/registration.o
	$(CXX) $(LDFLAGS) $^ -ltiff -o $@
$(BUILD)/plots-assess: $(BUILD)/research/plots/assess.o
	$(CXX) $(LDFLAGS) $^ -ltiff -o $@
$(BUILD)/plots-build: $(BUILD)/research/plots/build.o
	$(CXX) $(LDFLAGS) $^ -ltiff -lzstd -o $@
$(BUILD)/plots-facets: $(BUILD)/research/plots/facets.o $(BUILD)/engine/plots.o $(BUILD)/engine/gpu.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/plots-gpu: $(BUILD)/tests/plots_gpu.o $(BUILD)/engine/plots.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/plotscheck.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/plots-sweep: $(BUILD)/research/plots/sweep.o
	$(CXX) $(LDFLAGS) $^ -ltiff -o $@
PLOTS_CONTROL := $(addprefix $(BUILD)/shaders/plots-base-,land.comp.spv mirror.comp.spv panorama.comp.spv)
$(BUILD)/shaders/plots-base-%.comp.spv: shaders/%.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DFLY_PLOTS_CONTROL --depfile $@.d $< -o $@
$(BUILD)/plots-bench: $(BUILD)/research/plots/bench.o $(RENDER) | $(SHADERS) $(PLOTS_CONTROL)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/plots-weather: $(BUILD)/research/plots/weather.o
	$(CXX) $(LDFLAGS) $^ -ltiff -o $@
$(BUILD)/plots-aperture: $(BUILD)/research/plots/aperture.o $(BUILD)/engine/plots.o $(BUILD)/engine/gpu.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/plots-farms: $(BUILD)/research/plots/farms.o
	$(CXX) $(LDFLAGS) $^ -ltiff -o $@
$(BUILD)/plots-ground: $(BUILD)/research/plots/facility-ground.o $(GROUND) $(BUILD)/engine/lakes.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/plots-fields: $(BUILD)/tests/plots_fields.o $(BUILD)/engine/plots_place.o $(GROUND) $(BUILD)/engine/lakes.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
PLOTS_STAGES := $(addprefix $(BUILD)/shaders/plots_,solid.vert.spv solid.frag.spv strand.vert.spv strand.frag.spv contact.vert.spv contact.frag.spv)
$(BUILD)/research/plots/outings-renderer.cpp: engine/renderer.cpp research/plots/outings.py
	@mkdir -p $(@D)
	@python3 research/plots/outings.py >$@.tmp && mv $@.tmp $@
$(BUILD)/research/plots/outings-renderer.o: $(BUILD)/research/plots/outings-renderer.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(BUILD)/plots-visit: $(BUILD)/research/plots/outings.o $(BUILD)/research/plots/outings-renderer.o $(BUILD)/engine/plots_place.o $(BUILD)/engine/plots_farms.o $(filter-out $(BUILD)/engine/renderer.o,$(RENDER)) | $(SHADERS) $(PLOTS_STAGES)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
