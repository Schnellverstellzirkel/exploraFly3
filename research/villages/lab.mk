# Optional builders and timing harness. The regular tests live in addons/villages.mk.
-include $(wildcard $(BUILD)/research/villages/*.d)
$(BUILD)/villages-fit: $(BUILD)/research/villages/fit.o
	$(CXX) $(LDFLAGS) $^ -ltiff -o $@
$(BUILD)/villages-pack: $(BUILD)/research/villages/pack.o $(GROUND) $(BUILD)/engine/lakes.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
VILLAGES_BASE := $(filter-out $(BUILD)/engine/renderer.o,$(RENDER))
.cache/villages/renderer.cpp: engine/renderer.cpp research/villages/hook.py
	python3 research/villages/hook.py
-include $(BUILD)/.cache/villages/renderer.d
$(BUILD)/villages-lab: $(BUILD)/research/villages/lab.o $(BUILD)/.cache/villages/renderer.o $(VILLAGES_BASE) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
