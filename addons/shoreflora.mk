# Shoreline stones, glacial debris, blockfields and dwarf shrubs. See research/shoreflora.
SHORE_MESH := $(BUILD)/engine/shoreflora_mesh.o
SHORE := $(BUILD)/engine/shoreflora_chart.o $(BUILD)/engine/shoreflora_bush.o $(SHORE_MESH) $(BUILD)/engine/shoreflora_pages.o $(BUILD)/engine/shoreflora.o
SHORE_SHADERS := $(addprefix $(BUILD)/shaders/shoreflora,.comp.spv .vert.spv .frag.spv _contact.vert.spv _contact.frag.spv _bush.vert.spv _bush.frag.spv _leaf.vert.spv _leaf.frag.spv _mask.vert.spv _mask.frag.spv)
ADDON_OBJECTS += $(SHORE)
ADDON_SHADERS += $(SHORE_SHADERS)

check: $(BUILD)/shoreflora_mesh.ok $(BUILD)/shoreflora_pages.ok $(BUILD)/shoreflora.ok
$(BUILD)/shoreflora_mesh: $(BUILD)/tests/shoreflora_mesh.o $(SHORE_MESH)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/shoreflora_pages: $(BUILD)/tests/shoreflora_pages.o $(BUILD)/engine/shoreflora_pages.o $(BUILD)/engine/patches.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/shoreflora: $(BUILD)/tests/shoreflora.o $(SHORE) $(BUILD)/engine/lanes.o $(BUILD)/engine/lakes.o $(GPU) $(GROUND) $(BUILD)/engine/patches.o $(BUILD)/engine/branches_atlas.o | $(SHORE_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/shoreflora.ok: $(SHORE_SHADERS)

.SECONDEXPANSION:
check: $(BUILD)/shoreflora_chart.ok
$(BUILD)/shoreflora_chart: $(BUILD)/tests/shoreflora_chart.o $(BUILD)/engine/shoreflora_chart.o $(SHORE_MESH) $(BUILD)/engine/villages_clearance.o $(BUILD)/engine/lanes.o $(BUILD)/engine/lakes.o $(BUILD)/engine/survey.o $(BUILD)/engine/gpu.o $(GROUND) $$(CONTACT) $(PLANE)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
