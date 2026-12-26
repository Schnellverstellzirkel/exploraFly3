# Test only the subassembly and the production functions used to build it.
# Unrelated aircraft assemblies are discarded at link time.
$(BUILD)/engine/cockpit.o $(BUILD)/engine/wyvern.o: CXXFLAGS += -ffunction-sections -fdata-sections
$(BUILD)/cockpitframe: $(BUILD)/tests/cockpitframe.o $(addprefix $(BUILD)/engine/,cockpitframe.o loft.o cockpit.o wyvern.o)
	$(CXX) $(LDFLAGS) -Wl,--gc-sections $^ -o $@

$(BUILD)/cockpitframe-gpu: $(AIR_LIGHT) $(BUILD)/tests/cockpitframe_gpu.o $(SKY) $(addprefix $(BUILD)/engine/,cockpitframe.o loft.o cockpit.o wyvern.o frames.o material.o cockpit_faces.o lettering.o sights.o column.o seat.o) | $(AIR_LIGHT_SHADERS) $(addprefix $(BUILD)/shaders/,sky.comp.spv print.comp.spv wyvern.vert.spv cockpit.frag.spv)
	$(CXX) $(LDFLAGS) -Wl,--gc-sections $^ $(LDLIBS) -lpng -lzstd -o $@

$(BUILD)/cockpitframe-clearance: $(BUILD)/tests/cockpitframe_clearance.o $(GPU) $(addprefix $(BUILD)/engine/,cockpitframe.o loft.o cockpit.o wyvern.o aviator.o) | $(BUILD)/shaders/pilot-check.comp.spv
	$(CXX) $(LDFLAGS) -Wl,--gc-sections $^ $(LDLIBS) -o $@
