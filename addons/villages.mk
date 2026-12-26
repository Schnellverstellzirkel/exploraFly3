# Compact gable instances, static structures and their filtered solar shadows.
ADDON_OBJECTS += $(BUILD)/engine/villages.o $(BUILD)/engine/villages_clearance.o
ADDON_SHADERS += $(addprefix $(BUILD)/shaders/,villages.vert.spv villages.frag.spv villages_shadow.vert.spv villages_shadow.frag.spv)
.PHONY: check-villages
check-villages: $(BUILD)/villages $(BUILD)/villages-sun $(BUILD)/villages-clearance $(BUILD)/villages-footing
	$(BUILD)/villages
	$(BUILD)/villages-footing
	$(BUILD)/villages-sun
	$(BUILD)/villages-clearance
$(BUILD)/villages: $(BUILD)/tests/villages.o $(BUILD)/engine/villages.o $(BUILD)/engine/villages_clearance.o $(GROUND) $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/villages-sun: $(BUILD)/tests/villages_sun.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/villages_check.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/villages-clearance: $(BUILD)/tests/villages_clearance.o $(BUILD)/engine/villages_clearance.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/villages_clearance_check.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/villages-footing: $(BUILD)/tests/villages_footing.o $(GROUND) $(BUILD)/engine/lakes.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
