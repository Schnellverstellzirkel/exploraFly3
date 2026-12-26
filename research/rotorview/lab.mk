ROTOR_SRC = $(BUILD)/engine/rotorview.o $(BUILD)/engine/rotor.o $(BUILD)/engine/loft.o
ROTOR_GPU = $(BUILD)/engine/frames.o $(GPU)
ROTOR_SPV = $(addprefix $(BUILD)/shaders/,rotorview.vert.spv rotorview.frag.spv rotorview-cast.frag.spv)
$(BUILD)/rotorview: $(BUILD)/tests/rotorview.o $(ROTOR_SRC) $(ROTOR_GPU) | $(ROTOR_SPV) $(BUILD)/shaders/rotorview-mask.frag.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/shaders/rotorview-mask.frag.spv: shaders/rotorview.frag
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DROTOR_MASK=1 --depfile $@.d $< -o $@
$(BUILD)/rotorview: | $(addprefix $(BUILD)/shaders/rotorview-,reference.frag.spv reference.vert.spv resolve.comp.spv period.comp.spv shadow.comp.spv)
$(BUILD)/shaders/rotorview-%.spv: research/rotorview/%
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders --depfile $@.d $< -o $@
$(BUILD)/rotorview-shadow: $(BUILD)/research/rotorview/shadow.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/rotorview-cost: $(BUILD)/research/rotorview/cost.o $(filter-out $(BUILD)/engine/rotorview.o,$(PLANE)) $(GPU)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
-include $(wildcard $(BUILD)/research/rotorview/*.d)
