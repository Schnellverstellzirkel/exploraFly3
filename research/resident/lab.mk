# Extras for the standalone resident lab only. Use with -f Makefile -f research/resident/lab.mk
RESIDENT_CORE = $(GROUND) $(BUILD)/engine/lakes.o $(BUILD)/engine/patches.o
RESIDENT_GPU = $(BUILD)/engine/survey.o $(BUILD)/engine/gpu.o
$(BUILD)/resident-cost: $(BUILD)/research/resident/cost.o $(RESIDENT_CORE) $(RESIDENT_GPU)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
-include $(wildcard $(BUILD)/research/resident/*.d)
$(BUILD)/resident-runs: $(BUILD)/research/resident/check-runs.o $(RESIDENT_CORE)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/resident-scan: $(BUILD)/research/resident/scan.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/resident-blocks: $(BUILD)/research/resident/check-blocks.o $(BUILD)/engine/resident_lakes.o $(RESIDENT_CORE) $(BUILD)/engine/gpu.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/resident-resize: $(BUILD)/tests/resident_resize.o $(BUILD)/engine/resident_resize.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) -Wl,--wrap=vkAllocateMemory,--wrap=vkQueueSubmit2,--wrap=vkCreateImageView $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/resident-decode: $(BUILD)/research/resident/decode.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/resident-survey: $(BUILD)/tests/resident_survey.o $(RESIDENT_GPU)
	$(CXX) $(LDFLAGS) -Wl,--wrap=vkCreateImage,--wrap=vkGetPhysicalDeviceFormatProperties $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/resident-bounds: $(BUILD)/research/resident/bounds.o $(BUILD)/engine/patches.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/resident-cover: $(BUILD)/tests/resident_cover.o $(RESIDENT_GPU) $(GROUND)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
RESIDENT_WRAP = -Wl,--wrap=vkAllocateMemory,--wrap=vkFreeMemory,--wrap=vkQueueSubmit2,--wrap=vkQueueWaitIdle,--wrap=vkCreateGraphicsPipelines,--wrap=vkCreateComputePipelines
$(BUILD)/resident-heap: $(BUILD)/research/resident/heap.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $(RESIDENT_WRAP) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/resident-transfer: $(BUILD)/research/resident/transfer.o $(BUILD)/engine/gpu.o $(BUILD)/engine/frames.o $(GROUND)
	$(CXX) $(LDFLAGS) -Wl,--wrap=vkCreateDevice $^ $(LDLIBS) -lzstd -o $@
