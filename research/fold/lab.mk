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

# Optional comparison with the released locked fold. See SWEEP.md for the
# reference source. Only the two generators differ between the aircraft.
$(BUILD)/fold-reference.o: .cache/fold/released.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Dfold=releasedFold -MMD -MP -c $< -o $@
$(BUILD)/fold-compare.o: research/fold/measure.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DFOLD_RELEASE -MMD -MP -c $< -o $@
$(BUILD)/fold-boost: $(addprefix $(BUILD)/fold-,compare.o current.o reference.o) $(FOLD_RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/fold-reference.d $(BUILD)/fold-compare.d
