CLOUDS := $(BUILD)/engine/clouds.o
CLOUD_SHADERS := $(addprefix $(BUILD)/shaders/,cloudnoise.comp.spv cloudfield.comp.spv cloudshade.comp.spv cloudspread.comp.spv cloudaxis.comp.spv cloudpaths.comp.spv cloudray.comp.spv)
ADDON_OBJECTS += $(CLOUDS)
ADDON_SHADERS += $(CLOUD_SHADERS)
$(BUILD)/clouds: $(BUILD)/tests/clouds.o $(CLOUDS) $(GPU) $(BUILD)/engine/frames.o | $(CLOUD_SHADERS) $(BUILD)/shaders/cloudcheck.comp.spv $(BUILD)/shaders/cloudprobe.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
check: $(BUILD)/clouds.ok
$(BUILD)/cloudslab: $(BUILD)/research/clouds/slab.o $(CLOUDS) $(GPU) $(BUILD)/engine/frames.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
-include $(wildcard $(BUILD)/research/clouds/*.d)

$(BUILD)/cloudstep: $(BUILD)/tests/cloudstep.o $(CLOUDS) $(GPU) $(BUILD)/engine/frames.o | $(CLOUD_SHADERS) $(BUILD)/shaders/cloudstep.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
check: $(BUILD)/cloudstep.ok
$(BUILD)/cloudshell: $(BUILD)/tests/cloudshell.o $(GPU) | $(BUILD)/shaders/cloudshell.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
check: $(BUILD)/cloudshell.ok
$(BUILD)/cloudsource: $(BUILD)/tests/cloudsource.o $(CLOUDS) $(GPU) $(BUILD)/engine/frames.o | $(CLOUD_SHADERS) $(BUILD)/shaders/cloudsource.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
check: $(BUILD)/cloudsource.ok
$(BUILD)/cloudpath: $(BUILD)/tests/cloudpath.o $(CLOUDS) $(GPU) $(BUILD)/engine/frames.o | $(CLOUD_SHADERS) $(BUILD)/shaders/cloudpathcheck.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
check: $(BUILD)/cloudpath.ok
$(BUILD)/cloudtrace: $(BUILD)/tests/cloudtrace.o $(CLOUDS) $(GPU) $(BUILD)/engine/frames.o | $(CLOUD_SHADERS) $(BUILD)/shaders/cloudtrace.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
check: $(BUILD)/cloudtrace.ok
$(BUILD)/cloudsun: $(BUILD)/tests/cloudsun.o $(CLOUDS) $(SKY) $(BUILD)/engine/frames.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -o $@
check: $(BUILD)/cloudsun.ok
$(BUILD)/cloudground: $(BUILD)/tests/cloudground.o $(CLOUDS) $(GPU) $(BUILD)/engine/frames.o | $(CLOUD_SHADERS) $(BUILD)/shaders/cloudground.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
check: $(BUILD)/cloudground.ok
$(BUILD)/clouddetail: $(BUILD)/tests/clouddetail.o $(CLOUDS) $(GPU) $(BUILD)/engine/frames.o | $(CLOUD_SHADERS) $(BUILD)/shaders/clouddetail.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
check: $(BUILD)/clouddetail.ok
$(BUILD)/cloudshape: $(BUILD)/tests/cloudshape.o $(CLOUDS) $(GPU) $(BUILD)/engine/frames.o | $(CLOUD_SHADERS) $(BUILD)/shaders/cloudshape.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
check: $(BUILD)/cloudshape.ok
$(BUILD)/cloudmotion: $(BUILD)/tests/cloudmotion.o $(CLOUDS) $(GPU) $(BUILD)/engine/frames.o | $(CLOUD_SHADERS) $(BUILD)/shaders/cloudmotion.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
check: $(BUILD)/cloudmotion.ok
