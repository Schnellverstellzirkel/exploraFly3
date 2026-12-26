# Use with make -f Makefile -f research/fold/lab.mk BUILD=build-fold
# Optional A/B benchmark. The harness selects the old and new implementations
# when the renderer creates their immutable buffers.
FOLD_RENDER ?= $(filter-out $(BUILD)/engine/fold.o,$(RENDER))
$(BUILD)/fold-current.o: engine/fold.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Dfold=measuredFold -MMD -MP -c $< -o $@
$(BUILD)/fold-gpu: $(BUILD)/research/fold/measure.o $(BUILD)/fold-current.o $(FOLD_RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/fold-current.d $(BUILD)/research/fold/measure.d
