.SECONDEXPANSION:
WIND := $(BUILD)/engine/wind.o
CONTACT := $(BUILD)/engine/contact.o $(BUILD)/engine/contact.cliff.o $(BUILD)/engine/contact.hull.o $(BUILD)/engine/contact.recovery.o $(BUILD)/engine/contact.camera.o
ADDON_OBJECTS += $(WIND) $(CONTACT)
check: $(BUILD)/wind.ok $(BUILD)/contact.ok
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
$(BUILD)/contact: $(BUILD)/tests/contact.o $(CONTACT) $(GROUND) $$(PLANE)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/contact-bounds: $(BUILD)/research/wind/bounds.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/contact-motion: $(BUILD)/research/wind/motion.o $(BUILD)/engine/contact.hull.o $$(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/contact-plane: $(BUILD)/research/wind/plane.o $(BUILD)/engine/contact.hull.o $$(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/contact-wedge: $(BUILD)/research/wind/wedge.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/contact-arc: $(BUILD)/research/wind/arc.o $(BUILD)/engine/contact.hull.o $$(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/contact-trace: $(BUILD)/research/wind/trace.o $(CONTACT) $(GROUND) $$(PLANE)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/contact-guards: $(BUILD)/research/wind/guards.o $(GROUND) $(BUILD)/engine/lakes.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/contact-detail: $(BUILD)/research/wind/detail.o $(CONTACT) $(GROUND) $(BUILD)/engine/lakes.o $$(PLANE)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/contact-recovery: $(BUILD)/research/wind/recovery.o $(CONTACT) $(WIND) $(GROUND) $(BUILD)/engine/lakes.o $$(PLANE) $$(FLIGHT)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/contact-camera: $(BUILD)/research/wind/camera.o $(CONTACT) $(GROUND) $(BUILD)/engine/lakes.o $$(PLANE)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/contact-prune: $(BUILD)/research/wind/prune.o
	$(CXX) $(LDFLAGS) $^ -o $@
check: $(BUILD)/contact-cliff.ok
$(BUILD)/contact-cliff: $(BUILD)/tests/contact_cliff.o $(CONTACT) $(GROUND) $(BUILD)/engine/joint.o $$(PLANE)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@

check: $(BUILD)/cliff-support.ok
$(BUILD)/cliff-support: $(BUILD)/tests/cliff_support.o $(BUILD)/engine/cliff_exposure.o
	$(CXX) $(LDFLAGS) $^ -o $@
