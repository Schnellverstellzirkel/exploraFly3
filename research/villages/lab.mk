# Local trials only. Run make -f Makefile -f research/villages/lab.mk BUILD=build-villages ...
-include $(wildcard $(BUILD)/research/villages/*.d)
$(BUILD)/villages-fit: $(BUILD)/research/villages/fit.o
	$(CXX) $(LDFLAGS) $^ -ltiff -o $@
$(BUILD)/villages-pack: $(BUILD)/research/villages/pack.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
# Shared production world for independent integration tests.
VILLAGES_BASE := $(filter-out $(BUILD)/engine/renderer.o,$(RENDER))
VILLAGES_SPV := $(addprefix $(BUILD)/shaders/,villages.vert.spv villages.frag.spv villages_shadow.vert.spv villages_shadow.frag.spv)
$(BUILD)/villages-base: $(VILLAGES_BASE) | $(SHADERS)
	@touch $@
.cache/villages/renderer.cpp: engine/renderer.cpp research/villages/hook.py
	python3 research/villages/hook.py
-include $(BUILD)/.cache/villages/renderer.d
VILLAGES_EXTRAS := $(if $(wildcard engine/lanes_bridge.hpp),$(BUILD)/engine/lanes_bridge.o,)
$(BUILD)/villages-lab: $(VILLAGES_EXTRAS) $(BUILD)/research/villages/lab.o $(BUILD)/.cache/villages/renderer.o $(BUILD)/engine/villages.o $(VILLAGES_BASE) | $(VILLAGES_SPV) $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
