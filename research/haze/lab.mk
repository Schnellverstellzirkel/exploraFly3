# Opt-in only. From the project root, run
# make -f Makefile -f research/haze/lab.mk BUILD=build-haze build-haze/haze
-include $(wildcard $(BUILD)/research/haze/*.d)
$(BUILD)/shaders/haze%.comp.spv: research/haze/%.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -Iresearch/haze -I$(BUILD)/research/haze --depfile $@.d $< -o $@
$(BUILD)/haze: $(BUILD)/research/haze/paths.o $(RENDER) | $(SHADERS) $(BUILD)/shaders/hazepaths.comp.spv $(BUILD)/shaders/hazemistpack.comp.spv $(BUILD)/shaders/hazenoclip.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/shaders/hazenoclip.comp.spv: research/haze/mistpack.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DCLIP_UNDERGROUND=0 --depfile $@.d $< -o $@
$(BUILD)/shaders/hazepoison.comp.spv: research/haze/mistpack.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DCLIP_UNDERGROUND=2 --depfile $@.d $< -o $@

HAZE_MIRROR_LAYERS := 0 1 2 4 8 256
HAZE_BENCH_SPV := $(addprefix $(BUILD)/shaders/haze,land.comp.spv shared.comp.spv mistpack.comp.spv noclip.comp.spv poison.comp.spv) $(foreach i,$(HAZE_MIRROR_LAYERS),$(BUILD)/shaders/hazemirror$(i).comp.spv)
$(BUILD)/research/haze/mirror.comp: shaders/mirror.comp shaders/cloudview.glsl research/haze/variant.py
	@mkdir -p $(@D)
	@python3 research/haze/variant.py mirror $@
$(BUILD)/research/haze/land.comp: shaders/land.comp shaders/cloudview.glsl research/haze/variant.py
	@mkdir -p $(@D)
	@python3 research/haze/variant.py land $@
$(BUILD)/research/haze/shared.comp: shaders/mist.comp research/haze/variant.py
	@mkdir -p $(@D)
	@python3 research/haze/variant.py shared $@
$(BUILD)/shaders/hazemirror%.comp.spv: $(BUILD)/research/haze/mirror.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -Iresearch/haze -DSEGMENT_STEPS=$* --depfile $@.d $< -o $@
$(BUILD)/shaders/hazeland.comp.spv: $(BUILD)/research/haze/land.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -Iresearch/haze --depfile $@.d $< -o $@
$(BUILD)/shaders/hazeshared.comp.spv: $(BUILD)/research/haze/shared.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -Iresearch/haze --depfile $@.d $< -o $@
$(BUILD)/research/haze/%.frag: shaders/%.frag research/haze/variant.py
	@mkdir -p $(@D)
	@python3 research/haze/variant.py $* $@
$(BUILD)/shaders/haze%.frag.spv: $(BUILD)/research/haze/%.frag
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -Iresearch/haze --depfile $@.d $< -o $@
$(BUILD)/haze-bench: $(BUILD)/research/haze/bench.o $(RENDER) | $(SHADERS) $(HAZE_BENCH_SPV) $(BUILD)/shaders/hazeshoreflora.frag.spv $(BUILD)/shaders/hazevillages.frag.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/research/haze/bindings.inc: engine/renderer.cpp research/haze/variant.py
	@mkdir -p $(@D)
	@python3 research/haze/variant.py bindings $@
$(BUILD)/research/haze/bench.o: CPPFLAGS += -I$(BUILD)/research/haze
$(BUILD)/research/haze/bench.o: $(BUILD)/research/haze/bindings.inc

$(BUILD)/haze-local: $(BUILD)/research/haze/local.o $(RENDER) | $(SHADERS) $(BUILD)/shaders/hazelocal.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/research/haze/landscape_gas.glsl: shaders/landscape.glsl research/haze/variant.py
	@mkdir -p $(@D)
	@python3 research/haze/variant.py gas $@
$(BUILD)/shaders/hazelocal.comp.spv: $(BUILD)/research/haze/landscape_gas.glsl

$(BUILD)/haze-angular: $(BUILD)/research/haze/angular.o $(BUILD)/engine/air.o
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD)/research/haze/landscape_surface.glsl: shaders/landscape.glsl research/haze/variant.py
	@mkdir -p $(@D)
	@python3 research/haze/variant.py surface $@
$(BUILD)/shaders/hazesurface.comp.spv: $(BUILD)/research/haze/landscape_surface.glsl
$(BUILD)/shaders/hazefield.comp.spv: research/haze/mistpack.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -Iresearch/haze -DLOCAL_SOURCE=1 --depfile $@.d $< -o $@
HAZE_SOURCE_SPV = $(addprefix $(BUILD)/shaders/haze,surface.comp.spv sectors.comp.spv source.comp.spv read.comp.spv field.comp.spv mistpack.comp.spv)
$(BUILD)/shaders/hazereturn.comp.spv: research/haze/mistpack.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -Iresearch/haze -DREFLECTED_VOLUME=1 --depfile $@.d $< -o $@
$(BUILD)/shaders/hazereturnfield.comp.spv: research/haze/mistpack.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -Iresearch/haze -DREFLECTED_VOLUME=1 -DLOCAL_SOURCE=1 --depfile $@.d $< -o $@
$(BUILD)/haze-bench: | $(HAZE_SOURCE_SPV) $(BUILD)/shaders/hazereturn.comp.spv $(BUILD)/shaders/hazereturnfield.comp.spv
$(BUILD)/haze-source: $(BUILD)/research/haze/source.o $(RENDER) | $(SHADERS) $(HAZE_SOURCE_SPV)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
