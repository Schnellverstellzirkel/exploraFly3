SKYCHECK := $(BUILD)/research/skycheck
-include $(wildcard $(SKYCHECK)/*.d)
$(BUILD)/airtest: $(SKYCHECK)/check.o $(BUILD)/engine/air.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/skycases: $(SKYCHECK)/cases.o $(BUILD)/engine/air.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/skyref: $(SKYCHECK)/mc.o $(BUILD)/engine/air.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/skyflux: $(SKYCHECK)/flux.o $(BUILD)/engine/air.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/shaders/legacy.comp.spv $(BUILD)/shaders/read.comp.spv: $(BUILD)/shaders/%.spv: research/skycheck/%
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -Iresearch/skycheck --depfile $@.d $< -o $@
$(BUILD)/skygpu: $(SKYCHECK)/gpu.o $(GPU) $(BUILD)/engine/frames.o $(BUILD)/engine/sky.o | $(addprefix $(BUILD)/shaders/,sky.comp.spv legacy.comp.spv read.comp.spv)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/skyerrors: $(SKYCHECK)/errors.o $(BUILD)/engine/air.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/skydisc: $(SKYCHECK)/disc.o $(GPU) $(BUILD)/engine/sky.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/shaders/discprobe.comp.spv: research/skycheck/discprobe.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -Iresearch/skycheck --depfile $@.d $< -o $@
$(BUILD)/shaders/disc%.comp.spv: research/skycheck/disccost.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -Iresearch/skycheck -DMODE=$* --depfile $@.d $< -o $@
$(BUILD)/skydiscgpu: $(SKYCHECK)/discgpu.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/frames.o | $(addprefix $(BUILD)/shaders/,discprobe.comp.spv disc0.comp.spv disc1.comp.spv disc2.comp.spv)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/skylocal: $(SKYCHECK)/local.o $(BUILD)/engine/air.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(SKYCHECK)/eye.comp.spv: shaders/mirror.comp shaders/landscape.glsl
	@mkdir -p $(@D)
	@sed '/#include "landscape.glsl"/r shaders/landscape.glsl' $< | sed '/#include "landscape.glsl"/d;s/float limb=asin(horizon(max(.00001,.001\*options.z)));/float limb=direct.w;/' >$(@D)/eye.comp
	@test "$$(grep -c 'float limb=direct.w;' $(@D)/eye.comp)" = 2
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders --depfile $@.d $(@D)/eye.comp -o $@
$(BUILD)/skyab: $(SKYCHECK)/ab.o $(RENDER) | $(SHADERS) $(SKYCHECK)/eye.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(SKYCHECK)/oldland.comp.spv: shaders/land.comp research/skycheck/legacy.glsl
	@mkdir -p $(@D)
	@sed '/#include "landscape.glsl"/a #include "legacy.glsl"' $< | sed 's@solarDisc(ray,sun.xyz,lens,lens.up.w/float(dims.y),direct.w)@oldSolarDisc(ray,sun.xyz,lens.up.w/float(dims.y))@' >$(@D)/oldland.comp
	@grep -q 'oldSolarDisc(' $(@D)/oldland.comp
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -Iresearch/skycheck --depfile $@.d $(@D)/oldland.comp -o $@
$(BUILD)/skycost: $(SKYCHECK)/cost.o $(RENDER) | $(SHADERS) $(SKYCHECK)/oldland.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/skyspectral: $(SKYCHECK)/spectral.o $(BUILD)/engine/air.o
	$(CXX) $(LDFLAGS) $^ -o $@
