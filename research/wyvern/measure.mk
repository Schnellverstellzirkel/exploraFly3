# Offline only. Pose, mesh and target stay equal across interleaved frames.
# A private translation unit adds the disabled / full / compact selector.
REAR_LAB := $(BUILD)/research/wyvern
$(REAR_LAB)/variant.cpp: engine/aircraft.cpp research/wyvern/measure.mk
	@mkdir -p $(@D)
	sed -e 's/auto reflected = rearParameters/extern int rearTestMode; auto reflected = !rearTestMode ? RearState{}:rearParameters/' \
	    -e 's/if (rearCount \&\&/if (rearTestMode==2 \&\& rearCount \&\&/' $< > $@
	@test "$$(grep -c rearTestMode $@)" -eq 2
$(REAR_LAB)/variant.o: $(REAR_LAB)/variant.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(BUILD)/rear-pair: $(REAR_LAB)/variant.o $(REAR_LAB)/rear-pair.o $(filter-out $(BUILD)/engine/aircraft.o,$(RENDER)) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(wildcard $(REAR_LAB)/*.d)
