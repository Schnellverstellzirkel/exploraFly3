# Numerical camera checks. Include after the usual Makefile.
$(BUILD)/shaders/readout.comp.spv: research/optics/readout.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders --depfile $@.d $< -o $@
$(BUILD)/readout: $(BUILD)/research/optics/readout.o $(BUILD)/engine/optics.o $(GPU) | $(BUILD)/shaders/readout.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
-include $(BUILD)/research/optics/readout.d

# For replay analysis also include research/trace/lab.mk before this fragment.
$(BUILD)/readout-pose: $(BUILD)/research/optics/readout_pose.o $(TRACE_JOURNEY) $(TRACE_FLIGHT) $(WIND) $(GROUND) $(CONTACT) $(PLANE)
	$(CXX) $(LDFLAGS) -Wl,--gc-sections $^ -lzstd -o $@
-include $(BUILD)/research/optics/readout_pose.d
