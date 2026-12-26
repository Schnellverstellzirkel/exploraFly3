$(BUILD)/lanes-build: $(BUILD)/research/lanes/build.o $(GROUND) $(BUILD)/engine/gpu.o $(BUILD)/engine/lanes.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
-include $(wildcard $(BUILD)/research/lanes/*.d)

LANES_LAB := .cache/lanes/merged
LANES_SOURCES := $(LANES_LAB)/engine/renderer.cpp
LANES_INCLUDES := -I$(LANES_LAB)/engine
LANES_RENDER := $(filter-out $(BUILD)/engine/renderer.o,$(RENDER)) $(BUILD)/lanes-renderer.o
LANES_SHADERS := $(SHADERS) \
                 $(addprefix $(BUILD)/shaders/,land-base.comp.spv mirror-base.comp.spv)
$(BUILD)/lanes-renderer.o: $(LANES_SOURCES)
	@mkdir -p $(@D)
	$(CXX) $(LANES_INCLUDES) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(BUILD)/lanes-reference.o: tests/reference.cpp
	@mkdir -p $(@D)
	$(CXX) $(LANES_INCLUDES) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(BUILD)/lanes-look.o: tests/look.cpp
	@mkdir -p $(@D)
	$(CXX) $(LANES_INCLUDES) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(BUILD)/lanes-bench.o: research/lanes/bench.cpp
	@mkdir -p $(@D)
	$(CXX) $(LANES_INCLUDES) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(BUILD)/shaders/%-base.comp.spv: $(LANES_LAB)/shaders/%.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders --depfile $@.d $< -o $@
$(BUILD)/lanes-reference $(BUILD)/lanes-look $(BUILD)/lanes-bench: $(BUILD)/%: $(BUILD)/%.o $(LANES_RENDER) | $(LANES_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(wildcard $(BUILD)/lanes-*.d)

$(BUILD)/lanes-fit: $(BUILD)/research/lanes/fit.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -ltiff -lzstd -o $@
$(BUILD)/lanes-runoff: $(BUILD)/research/lanes/runoff.o $(GROUND) $(BUILD)/engine/gpu.o $(BUILD)/engine/lanes.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@

$(BUILD)/lanes-access: $(BUILD)/research/lanes/access.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -ltiff -lzstd -o $@

$(BUILD)/lanes-guards: $(BUILD)/research/lanes/guards.o $(GROUND) $(BUILD)/engine/gpu.o $(BUILD)/engine/lanes.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@

$(BUILD)/lanes-grades: $(BUILD)/research/lanes/grades.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -ltiff -lzstd -o $@

$(BUILD)/road-input: $(BUILD)/research/lanes/road-input.o $(GROUND) $(BUILD)/engine/lakes.o
	$(CXX) $(LDFLAGS) $^ -ltiff -lzstd -o $@

$(BUILD)/roadbed: $(BUILD)/research/lanes/roadbed.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
