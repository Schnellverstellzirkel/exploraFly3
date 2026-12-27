# The cockpit shares the existing static airframe vertex and index buffers.
PLANE += $(BUILD)/engine/cockpit_faces.o
PLANE += $(BUILD)/engine/sights.o $(BUILD)/engine/column.o $(BUILD)/engine/seat.o $(BUILD)/engine/cockpitframe.o
$(BUILD)/cockpit: $(BUILD)/tests/cockpit.o $(BUILD)/engine/cockpit.o $$(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
ADDON_SHADERS += $(BUILD)/shaders/panel.vert.spv $(BUILD)/shaders/panel.frag.spv
ADDON_SHADERS += $(BUILD)/shaders/chart.comp.spv $(BUILD)/shaders/chart.frag.spv
