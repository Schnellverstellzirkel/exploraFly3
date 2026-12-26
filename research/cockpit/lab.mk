$(BUILD)/cockpit-profile: $(BUILD)/research/cockpit/profile.o $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) -Wl,--wrap=vkCmdDrawIndexed $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/cockpit-coverage: $(BUILD)/research/cockpit/coverage.o
	$(CXX) $(LDFLAGS) $^ -o $@
-include $(wildcard $(BUILD)/research/cockpit/*.d)
$(BUILD)/cockpit-filter: $(BUILD)/research/cockpit/filter.o $(BUILD)/engine/cockpit_faces.o $(BUILD)/engine/lettering.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/cockpit-bounce: $(BUILD)/research/cockpit/bounce.o $(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/cockpit-clearance: $(BUILD)/research/cockpit/clearance.o $(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/cockpit-lamps: $(BUILD)/research/cockpit/lamps.o $(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
