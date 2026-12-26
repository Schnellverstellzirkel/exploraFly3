# Optional window measurements, included after the main makefile.
$(BUILD)/framing-window: $(BUILD)/research/framing/window.o $(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
-include $(wildcard $(BUILD)/research/framing/*.d)
$(BUILD)/framing-register: $(BUILD)/research/framing/register.o $(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@

# Compare the two window assemblies using the same shade, cull and camera
# code. Generate both variants under BUILD without touching engine sources.
FRAMING_DIR := $(BUILD)/research/framing
$(FRAMING_DIR)/before.cpp: engine/wyvern.cpp research/framing/reference.sed
	@mkdir -p $(@D)
	sed -f research/framing/reference.sed $< > $@
	@grep -Fq 'patch(windscreen, 16, 14' $@
	@grep -Fq 'b.rod(rail, {s' $@
	@! grep -q 'hoodGlass(\*this)' $@
$(FRAMING_DIR)/camera.cpp: tests/wyvern-shot.cpp research/framing/timing.sed
	@mkdir -p $(@D)
	sed -f research/framing/timing.sed $< > $@
	@grep -q 'cast+draw' $@
$(FRAMING_DIR)/before.o $(FRAMING_DIR)/camera.o: %.o: %.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(BUILD)/framing-before: $(FRAMING_DIR)/camera.o $(FRAMING_DIR)/before.o $(filter-out $(BUILD)/engine/wyvern.o,$(RENDER)) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/framing-after: $(FRAMING_DIR)/camera.o $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/framing-seal: $(BUILD)/research/framing/seal.o $(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
