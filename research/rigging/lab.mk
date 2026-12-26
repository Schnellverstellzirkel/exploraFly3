# Optional workbench. See README.md for invocations and interpretation.
riggingModel := $(sort $(PLANE) $(BUILD)/engine/rigging.o)
riggingRender := $(filter-out $(BUILD)/engine/rigging.o,$(RENDER))
riggingShaders := $(SHADERS) $(BUILD)/shaders/rigging-integral.comp.spv
riggingLab := $(BUILD)/research/rigging

$(BUILD)/rigging: $(BUILD)/tests/rigging.o $(riggingModel)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/rigging-motion: $(riggingLab)/motion.o $(RENDER) | $(riggingShaders)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/rigging-reference: $(riggingLab)/motion.o $(riggingLab)/physical.o $(riggingLab)/source.o $(riggingRender) | $(riggingShaders)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/rigging-cost: $(riggingLab)/bench.o $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/rigging-empty: $(riggingLab)/bench.o $(riggingLab)/variant.o $(riggingRender) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@

# Force the source mesh for the supersampling oracle without changing the
# production renderer, shader code, camera or any other aircraft parts.
$(riggingLab)/physical.o: research/rigging/variant.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DPHYSICAL_RIGGING -MMD -MP -c $< -o $@
$(riggingLab)/source.o: engine/rigging.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Drigging=physicalRigging -DriggingGlass=unusedProxy -MMD -MP -c $< -o $@
$(BUILD)/shaders/rigging-integral.comp.spv: research/rigging/integral.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders --depfile $@.d $< -o $@
-include $(wildcard $(riggingLab)/*.d)
