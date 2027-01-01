-include $(wildcard $(BUILD)/research/forest/rooting/*.d)

$(BUILD)/shaders/stem_contact.comp.spv: research/forest/rooting/contact.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders --depfile $@.d $< -o $@

$(BUILD)/forest-contact: $(BUILD)/research/forest/rooting/contact.o $(addprefix $(BUILD)/engine/,crowns-pages.o crowns.o lanes.o survey.o) $(GPU) $(GROUND) | $(BUILD)/shaders/stem_contact.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
