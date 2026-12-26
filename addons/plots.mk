ADDON_OBJECTS += $(BUILD)/engine/plots.o
check: $(BUILD)/plots-test.ok
$(BUILD)/plots-test.ok: assets/olden.plots.v2.zst
$(BUILD)/plots-test: $(BUILD)/tests/plots.o $(BUILD)/engine/plots.o $(BUILD)/engine/gpu.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
