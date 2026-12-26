# Aircraft-only targets. The main makefile defines FLIGHT and RENDER later.
PLANE += $(BUILD)/engine/exterior.o $(BUILD)/engine/lettering.o $(BUILD)/engine/aviator.o
PLANE += $(BUILD)/engine/cockpit.o $(BUILD)/engine/empennage.o $(BUILD)/engine/stencil.o
PLANE += $(BUILD)/engine/fold.o $(BUILD)/engine/hinges.o $(BUILD)/engine/rigging.o
PLANE += $(BUILD)/engine/cooling.o $(BUILD)/engine/framing.o
EXTRA_PLANE_SHADERS += $(BUILD)/shaders/cockpit.frag.spv
ADDON_OBJECTS += $(BUILD)/engine/rotorview.o
EXTRA_PLANE_SHADERS += $(addprefix $(BUILD)/shaders/,rotorview.vert.spv rotorview.frag.spv rotorview-cast.frag.spv)
.SECONDEXPANSION:
check: $(BUILD)/propulsion.ok $(BUILD)/handling.ok
$(BUILD)/propulsion: $(BUILD)/tests/propulsion.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/handling: $(BUILD)/tests/handling.o $$(FLIGHT)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/wyvern-shot: $(BUILD)/tests/wyvern-shot.o $$(RENDER) $$(FLIGHT) | $$(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
check: $(BUILD)/lettering.ok $(BUILD)/mounts.ok
$(BUILD)/lettering: $(BUILD)/tests/lettering.o $(BUILD)/engine/lettering.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/mounts: $(BUILD)/tests/mounts.o $$(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
check: $(BUILD)/stencil.ok
$(BUILD)/stencil: $(BUILD)/tests/stencil.o $(BUILD)/engine/stencil.o $(BUILD)/engine/lettering.o
	$(CXX) $(LDFLAGS) $^ -o $@
check: $(BUILD)/hinges.ok
$(BUILD)/hinges: $(BUILD)/tests/hinges.o $(BUILD)/engine/hinges.o $(BUILD)/engine/foil.o $(BUILD)/engine/tail.o $(BUILD)/engine/loft.o
	$(CXX) $(LDFLAGS) $^ -o $@
check: $(BUILD)/fold.ok
$(BUILD)/fold: $(BUILD)/tests/fold.o $(BUILD)/engine/fold.o $(BUILD)/engine/hinges.o $(BUILD)/engine/foil.o $(BUILD)/engine/tail.o $(BUILD)/engine/loft.o
	$(CXX) $(LDFLAGS) $^ -o $@
check: $(BUILD)/framing.ok
$(BUILD)/framing: $(BUILD)/tests/framing.o $$(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/naval: $(BUILD)/tests/naval.o $(BUILD)/engine/lettering.o $$(GPU) | $(BUILD)/shaders/naval-probe.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/rearview: $(BUILD)/tests/rearview.o
	$(CXX) $(LDFLAGS) $^ -o $@
