# Isolate the hood surface and the two panel fittings needed by the tub.
# Unused build() and cockpit() sections are discarded by the test links.
SEAT_COMMON := $(BUILD)/engine/seat.o $(BUILD)/engine/loft.o $(BUILD)/engine/aviator.o
SEAT_CABIN := $(BUILD)/research/seat/hood.o $(BUILD)/engine/framing.o
SEAT_SHADERS := $(addprefix $(BUILD)/shaders/,sky.comp.spv print.comp.spv wyvern.vert.spv wyvern.frag.spv panel.vert.spv panel.frag.spv)

$(BUILD)/seat: $(BUILD)/tests/seat.o $(SEAT_COMMON) $(SEAT_CABIN)
	$(CXX) $(LDFLAGS) -Wl,--gc-sections $^ -o $@

$(BUILD)/seat-fit: $(BUILD)/tests/seat-fit.o $(SEAT_COMMON) $(SEAT_CABIN) \
                   $(BUILD)/engine/cockpitframe.o $(BUILD)/engine/column.o \
                   $(BUILD)/research/seat/instrument.o $(GPU) | $(BUILD)/shaders/pilot-check.comp.spv
	$(CXX) $(LDFLAGS) -Wl,--gc-sections $^ $(LDLIBS) -o $@

$(BUILD)/research/seat/hood.o: engine/wyvern.cpp
$(BUILD)/research/seat/instrument.o: engine/cockpit.cpp
$(BUILD)/research/seat/hood.o $(BUILD)/research/seat/instrument.o:
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -ffunction-sections -fdata-sections -MMD -MP -c $< -o $@

$(BUILD)/seat-bench: $(BUILD)/research/seat/bench.o $(SEAT_COMMON) \
                     $(BUILD)/engine/lettering.o $(BUILD)/engine/cockpit_faces.o $(BUILD)/engine/frames.o $(SKY) \
                     $(BUILD)/engine/material.o $(AIR_LIGHT) | $(AIR_LIGHT_SHADERS) $(SEAT_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@

-include $(BUILD)/research/seat/hood.d $(BUILD)/research/seat/instrument.d $(BUILD)/research/seat/bench.d

$(BUILD)/seat-fabric: $(BUILD)/tests/seat-fabric.o
	$(CXX) $(LDFLAGS) $^ -o $@
