$(BUILD)/shaders/optics_dof_dilate.comp.spv: shaders/optics_dof.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DDOF_DILATE --depfile $@.d $< -o $@
$(BUILD)/shaders/optics_dof_gather.comp.spv: shaders/optics_dof.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DDOF_GATHER --depfile $@.d $< -o $@
ADDON_SHADERS += $(BUILD)/shaders/optics_dof_dilate.comp.spv $(BUILD)/shaders/optics_dof_gather.comp.spv $(BUILD)/shaders/optics_dof.comp.spv $(BUILD)/shaders/optics_dof.native.comp.spv
$(BUILD)/optics_gpu: | $(BUILD)/shaders/optics_dof_dilate.comp.spv $(BUILD)/shaders/optics_dof_gather.comp.spv $(BUILD)/shaders/optics_dof.comp.spv $(BUILD)/shaders/optics_dof.native.comp.spv
