# Shoreline stones, glacial debris and blockfields. See research/shoreflora.
SHORE_MESH := $(BUILD)/engine/shoreflora_mesh.o
SHORE := $(SHORE_MESH) $(BUILD)/engine/shoreflora_pages.o $(BUILD)/engine/shoreflora.o
SHORE_SHADERS := $(addprefix $(BUILD)/shaders/shoreflora,.comp.spv .vert.spv .frag.spv _contact.vert.spv _contact.frag.spv)
ADDON_OBJECTS += $(SHORE)
ADDON_SHADERS += $(SHORE_SHADERS)

check: $(BUILD)/shoreflora_mesh.ok $(BUILD)/shoreflora_pages.ok $(BUILD)/shoreflora.ok
$(BUILD)/shoreflora_mesh: $(BUILD)/tests/shoreflora_mesh.o $(SHORE_MESH)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/shoreflora_pages: $(BUILD)/tests/shoreflora_pages.o $(BUILD)/engine/shoreflora_pages.o $(BUILD)/engine/patches.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/shoreflora: $(BUILD)/tests/shoreflora.o $(SHORE) $(GPU) $(GROUND) $(BUILD)/engine/patches.o | $(SHORE_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/shoreflora.ok: $(SHORE_SHADERS)
