# Optional studies only. Invoke make -f Makefile -f research/stencil/lab.mk.
STENCIL_SHAPE := $(BUILD)/engine/stencil.o $(BUILD)/engine/lettering.o
-include $(wildcard $(BUILD)/research/stencil/*.d)
$(BUILD)/shaders/stencil-sample.comp.spv: research/stencil/sample.comp shaders/stencil_filter.glsl
	@mkdir -p $(@D)
	$(GLSL) -V --target-env vulkan1.2 -Ishaders $< -o $@
$(BUILD)/stencil-sample: $(BUILD)/research/stencil/sample.o $(STENCIL_SHAPE) $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/stencil-sample.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

# Feed an alternate pipeline exactly the live bindings. Both pipelines
# use the same mesh, takes, uniforms and draw path in a single process.
$(BUILD)/shaders/stencil-plain.frag.spv: shaders/wyvern.frag $(BUILD)/shaders/wyvern.frag.spv
	@grep -q 'serviceMarks(' $<
	sed '/serviceMarks(/d' $< > $(@:.spv=)
	$(GLSL) -V --target-env vulkan1.2 -Ishaders $(@:.spv=) -o $@
$(BUILD)/research/stencil/timed.o: engine/aircraft.cpp
	@mkdir -p $(@D)
	@grep -q 'hull.graphics(' $<
	sed '/hull.graphics(/a\    extern Pass *plainStencils; plainStencils->graphics(gpu, "wyvern.vert", "stencil-plain.frag", mode, bindings, sizeof(State));' $< > $(@:.o=.cpp)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $(@:.o=.cpp) -o $@
$(BUILD)/stencil-study: $(BUILD)/research/stencil/study.o $(BUILD)/research/stencil/timed.o $(filter-out $(BUILD)/engine/aircraft.o,$(RENDER)) $(FLIGHT) | $(SHADERS) $(BUILD)/shaders/stencil-plain.frag.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@

$(BUILD)/stencil-register: $(BUILD)/research/stencil/register.o $(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD)/stencil-walk: $(BUILD)/research/stencil/walk.o
	$(CXX) $(LDFLAGS) $^ -o $@
