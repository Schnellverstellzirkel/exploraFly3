# Test only the subassembly and the production functions used to build it.
# Use private objects for function sections so a prior game build cannot
# prevent discarding unrelated aircraft assemblies at link time.
FRAME_LAB := $(BUILD)/research/cockpitframe
FRAME_MODEL := $(addprefix $(FRAME_LAB)/,cockpit.o wyvern.o)
FRAME_PARTS := $(FRAME_MODEL) $(addprefix $(BUILD)/engine/,cockpitframe.o loft.o)
$(FRAME_LAB)/%.o: engine/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@
-include $(FRAME_MODEL:.o=.d)

$(BUILD)/cockpitframe: $(BUILD)/tests/cockpitframe.o $(FRAME_PARTS) $(BUILD)/engine/framing.o
	$(CXX) $(LDFLAGS) -Wl,--gc-sections $^ -o $@

$(BUILD)/cockpitframe-gpu: $(AIR_LIGHT) $(BUILD)/tests/cockpitframe_gpu.o $(SKY) $(FRAME_PARTS) $(addprefix $(BUILD)/engine/,frames.o material.o cockpit_faces.o lettering.o sights.o column.o seat.o) | $(AIR_LIGHT_SHADERS) $(addprefix $(BUILD)/shaders/,sky.comp.spv print.comp.spv wyvern.vert.spv cockpit.frag.spv)
	$(CXX) $(LDFLAGS) -Wl,--gc-sections $^ $(LDLIBS) -lpng -lzstd -o $@

$(BUILD)/cockpitframe-clearance: $(BUILD)/tests/cockpitframe_clearance.o $(GPU) $(FRAME_PARTS) $(BUILD)/engine/aviator.o | $(BUILD)/shaders/pilot-check.comp.spv
	$(CXX) $(LDFLAGS) -Wl,--gc-sections $^ $(LDLIBS) -o $@
