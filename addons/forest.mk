# One measured stem distribution for near meshes and distant canopy.
ADDON_OBJECTS += $(addprefix $(BUILD)/engine/,forest.o branches.o branches_atlas.o)
ADDON_SHADERS += $(addprefix $(BUILD)/shaders/,forest.vert.spv forest.frag.spv boughs.vert.spv boughs.frag.spv)
