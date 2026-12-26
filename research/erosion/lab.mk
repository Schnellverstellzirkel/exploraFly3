# Optional laboratory, invoked with -f Makefile -f research/erosion/lab.mk.
$(BUILD)/erosion-sample.so: research/erosion/sample.cpp engine/erosion.hpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -fPIC -shared $< -o $@

EROSION_LAB_SHADERS := $(addprefix $(BUILD)/shaders/erosion-,BASE.comp.spv VERTEX.comp.spv WATER.comp.spv CHECK.comp.spv WETCHECK.comp.spv FULL.comp.spv CONTACT.comp.spv NORMAL.comp.spv)
EROSION_LAB_SHADERS += $(BUILD)/shaders/erosion_morphcheck.comp.spv
$(BUILD)/shaders/erosion-%.comp.spv: shaders/erosioncheck.comp shaders/grade.glsl shaders/erosion.glsl shaders/grid.glsl
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DEROSION_$*=1 $< -o $@

$(BUILD)/erosion-gpu: $(BUILD)/tests/erosion_gpu.o $(BUILD)/engine/frames.o $(GROUND) $(BUILD)/engine/lakes.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(EROSION_LAB_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@

$(BUILD)/erosion: $(BUILD)/tests/erosion.o $(GROUND) $(BUILD)/engine/lakes.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@

# Isolated test of the production patch selector and terrain vertex pipeline.
$(BUILD)/shaders/erosion-%.vert.spv: shaders/terrain.vert shaders/erosion.glsl shaders/grid.glsl research/erosion/lab.mk
	@mkdir -p $(@D)
	@grep -qF ':erosionHeight(heights,grid,cell,lakeMask);' $<
	@sed $(if $(filter water,$*),,-e '/uniform sampler2D lakeMask;/d') \
	      -e '/float h=tile.z>=1\./,/:erosionHeight(/c\    float h=$(if $(filter branch water,$*),tile.z>=1.?elevation(heights,grid,cell):)erosionHeight(heights,grid,cell,$(if $(filter water,$*),lakeMask,0.));' $< > $(@:.spv=)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders $(@:.spv=) -o $@
$(BUILD)/erosion-mesh: $(BUILD)/research/erosion/mesh.o $(RELIEF) $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/frames.o $(BUILD)/engine/lakes.o | $(BUILD)/shaders/terrain.vert.spv $(BUILD)/shaders/erosion-branch.vert.spv $(BUILD)/shaders/erosion-fine.vert.spv $(BUILD)/shaders/erosion-water.vert.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
-include $(wildcard $(BUILD)/research/erosion/*.d)

$(BUILD)/erosion-view: $(BUILD)/research/erosion/view.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@

# Optical laboratory. Renderer and shading variants are generated in a private
# tree. An in-place shader import cannot accidentally replace the real land pass.
EROSION_LAB := $(BUILD)/normal
EROSION_SOURCES := $(addprefix $(EROSION_LAB)/,renderer.cpp renderer.hpp views.hpp land.comp landscape.glsl sweep.comp sweep.glsl)
$(EROSION_SOURCES) &: research/erosion/lab.py engine/renderer.cpp engine/renderer.hpp engine/views.hpp shaders/land.comp shaders/landscape.glsl
	python3 research/erosion/lab.py $(EROSION_LAB)
$(EROSION_LAB)/renderer.o: $(EROSION_LAB)/renderer.cpp $(EROSION_LAB)/renderer.hpp
	$(CXX) -I$(EROSION_LAB) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(EROSION_LAB)/%.o: tests/%.cpp $(EROSION_LAB)/renderer.hpp
	$(CXX) -I$(EROSION_LAB) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(BUILD)/shaders/erosion-%.land.comp.spv: $(EROSION_LAB)/land.comp $(EROSION_LAB)/landscape.glsl shaders/erosion.glsl shaders/erosion_cache.glsl
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -DEROSION_$*=1 --depfile $@.d $< -o $@
$(BUILD)/shaders/erosion-SWEEP.land.comp.spv: $(EROSION_LAB)/sweep.comp $(EROSION_LAB)/sweep.glsl research/erosion/erosion_filter.glsl
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders -Iresearch/erosion -DEROSION_CACHE=1 --depfile $@.d $< -o $@
EROSION_MODES := $(addprefix $(BUILD)/shaders/erosion-,CACHE.land.comp.spv DIRECT.land.comp.spv BASE.land.comp.spv SWEEP.land.comp.spv)
EROSION_RENDER := $(filter-out $(BUILD)/engine/renderer.o $(BUILD)/engine/erosion_cache.o,$(RENDER)) $(EROSION_LAB)/renderer.o $(BUILD)/engine/erosion_cache.o
$(EROSION_LAB)/erosion_normal.o: $(EROSION_LAB)/views.hpp
$(BUILD)/erosion-normal: $(EROSION_LAB)/erosion_normal.o $(EROSION_RENDER) | $(SHADERS) $(BUILD)/shaders/erosion_cache.comp.spv $(EROSION_MODES)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(wildcard $(EROSION_LAB)/*.d)
$(BUILD)/erosion-facet: $(BUILD)/tests/erosion_facet.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/erosion_facetcheck.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/erosion-cache: $(BUILD)/tests/erosion_cache.o $(BUILD)/engine/erosion_cache.o $(GROUND) $(BUILD)/engine/lakes.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/erosion_cache.comp.spv $(BUILD)/shaders/erosion_cachecheck.comp.spv $(BUILD)/shaders/relief.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/erosion-cost: $(BUILD)/research/erosion/cache_cost.o $(BUILD)/engine/erosion_cache.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/frames.o $(GROUND) $(BUILD)/engine/lakes.o | $(BUILD)/shaders/erosion_cache.comp.spv $(BUILD)/shaders/relief.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
