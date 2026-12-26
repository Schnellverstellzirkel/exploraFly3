# Optional laboratory, invoked with -f Makefile -f research/erosion/lab.mk.
$(BUILD)/erosion-sample.so: research/erosion/sample.cpp engine/erosion.hpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -fPIC -shared $< -o $@

EROSION_LAB_SHADERS := $(addprefix $(BUILD)/shaders/erosion-,BASE.comp.spv VERTEX.comp.spv WATER.comp.spv CHECK.comp.spv WETCHECK.comp.spv FULL.comp.spv)
$(BUILD)/shaders/erosion-%.comp.spv: shaders/erosioncheck.comp shaders/erosion.glsl shaders/grid.glsl
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DEROSION_$*=1 $< -o $@

$(BUILD)/erosion-gpu: $(BUILD)/tests/erosion_gpu.o $(BUILD)/engine/frames.o $(GROUND) $(BUILD)/engine/lakes.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(EROSION_LAB_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@

$(BUILD)/erosion: $(BUILD)/tests/erosion.o $(GROUND) $(BUILD)/engine/lakes.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@

# Isolated test of the production patch selector and terrain vertex pipeline.
$(BUILD)/shaders/erosion-%.vert.spv: shaders/terrain.vert shaders/erosion.glsl shaders/grid.glsl research/erosion/lab.mk
	@mkdir -p $(@D)
	@grep -qF 'float h=elevation(heights,grid,cell);' $<
	@sed -e '/#include "grid.glsl"/a #include "erosion.glsl"' \
	      $(if $(filter water,$*),-e '/uniform sampler2D heights;/a layout(binding=2) uniform sampler2D lakes;') \
	      -e 's/float h=elevation(heights,grid,cell);/float h=$(if $(filter branch water,$*),tile.z>=1.?elevation(heights,grid,cell):)erosionHeight(heights,grid,cell,$(if $(filter water,$*),lakes,0.));/' $< > $(@:.spv=)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders $(@:.spv=) -o $@
$(BUILD)/erosion-mesh: $(BUILD)/research/erosion/mesh.o $(RELIEF) $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/frames.o $(BUILD)/engine/lakes.o | $(BUILD)/shaders/terrain.vert.spv $(BUILD)/shaders/erosion-branch.vert.spv $(BUILD)/shaders/erosion-fine.vert.spv $(BUILD)/shaders/erosion-water.vert.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
-include $(wildcard $(BUILD)/research/erosion/*.d)

$(BUILD)/erosion-view: $(BUILD)/research/erosion/view.o $(RENDER) | $(SHADERS) $(BUILD)/shaders/erosion-water.vert.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
