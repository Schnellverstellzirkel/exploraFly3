# Immutable Kartverket / NVDB road and trail index. See research/lanes.
ADDON_OBJECTS += $(BUILD)/engine/lanes.o $(BUILD)/engine/lanes_bridge.o $(BUILD)/engine/lanes_rail.o
$(BUILD)/lanes-check: $(BUILD)/tests/lanes-check.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/lanes.o | $(BUILD)/shaders/lanes-check.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/lanes-bridge: $(BUILD)/tests/lanes-bridge.o $(BUILD)/engine/lanes_bridge.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/lanes-guards-check: $(BUILD)/tests/lanes-guards-check.o $(BUILD)/engine/lanes_rail.o $(BUILD)/engine/lanes_bridge.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@

$(BUILD)/grades: $(BUILD)/tests/grades.o $(BUILD)/engine/lakes.o $(GROUND) $(GPU) | $(BUILD)/shaders/gradecheck.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
check: $(BUILD)/grades.ok $(BUILD)/lanes-bridge.ok $(BUILD)/lanes-guards-check.ok
$(BUILD)/grades.ok: assets/olden.grade.zst assets/fjord.grade.zst assets/olden.crag.zst assets/fjord.crag.zst \
                    assets/olden.bands.zst assets/fjord.bands.zst $(BUILD)/shaders/gradecheck.comp.spv
