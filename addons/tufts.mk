ADDON_OBJECTS += $(BUILD)/engine/tufts.o
ADDON_SHADERS += $(addprefix $(BUILD)/shaders/,tufts.comp.spv tufts.vert.spv tufts.frag.spv)
.SECONDEXPANSION:
$(BUILD)/tufts: $(BUILD)/tests/tufts.o $$(RENDER) | $$(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
