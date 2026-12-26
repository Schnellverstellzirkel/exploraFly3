.SECONDEXPANSION:
WIND := $(BUILD)/engine/wind.o
ADDON_OBJECTS += $(WIND)
check: $(BUILD)/wind.ok
$(BUILD)/wind: $(BUILD)/tests/wind.o $(WIND) $(GROUND) $$(FLIGHT)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/wind-shelter: $(BUILD)/research/wind/shelter.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/wind-gradients: $(BUILD)/research/wind/gradients.o $(WIND) $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
-include $(wildcard $(BUILD)/research/wind/*.d)
$(BUILD)/wind-coherence: $(BUILD)/research/wind/coherence.o $(WIND) $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/wind-temper: $(BUILD)/research/wind/temper.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/wind-thermals: $(BUILD)/research/wind/thermals.o $(WIND) $(GROUND) $(BUILD)/engine/lakes.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/wind-flight: $(BUILD)/research/wind/flight.o $(WIND) $(GROUND) $$(FLIGHT)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/wind-wing: $(BUILD)/research/wind/wing.o $(WIND) $(GROUND) $$(FLIGHT) $$(PLANE)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/contact-surface: $(BUILD)/research/wind/terrain.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/contact-shape: $(BUILD)/research/wind/shape.o $(BUILD)/engine/contact.hull.o $$(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/contact: $(BUILD)/tests/contact.o $(BUILD)/engine/contact.hull.o $(GROUND) $$(PLANE)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/contact-bounds: $(BUILD)/research/wind/bounds.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/contact-motion: $(BUILD)/research/wind/motion.o $(BUILD)/engine/contact.hull.o $$(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
