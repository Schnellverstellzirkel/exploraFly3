# GPU projection of the near forest geometry into directional crown views.
ADDON_OBJECTS += $(BUILD)/engine/bough_atlas.o
ADDON_SHADERS += $(addprefix $(BUILD)/shaders/,bough_atlas.vert.spv bough_atlas.frag.spv bough_atlas.comp.spv)
