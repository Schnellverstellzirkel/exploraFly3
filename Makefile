CXX ?= g++
BUILD ?= build
LOCAL := $(CURDIR)/.deps/usr
CPPFLAGS += -Iengine -isystem $(LOCAL)/include -isystem $(LOCAL)/include/x86_64-linux-gnu
CXXFLAGS ?= -O3 -g0
CXXFLAGS += -std=c++20 -Wall -Wextra -Wpedantic -Wshadow -Wno-missing-field-initializers -ffp-contract=off
LDLIBS += -l:libvulkan.so.1
ADDON_LIBS =
.PHONY: check
check: $(BUILD)/readback $(BUILD)/lens $(BUILD)/sun $(BUILD)/scatter $(BUILD)/sampling $(BUILD)/heights $(BUILD)/horizon $(BUILD)/ground $(BUILD)/patches $(BUILD)/relief $(BUILD)/shadow $(BUILD)/skyview $(BUILD)/stone $(BUILD)/spectrum $(BUILD)/waves $(BUILD)/filter
	$(BUILD)/spectrum
	$(BUILD)/waves
	$(BUILD)/filter
	$(BUILD)/stone
	$(BUILD)/skyview
	$(BUILD)/shadow
	$(BUILD)/patches
	$(BUILD)/relief
	$(BUILD)/ground
	$(BUILD)/heights
	$(BUILD)/horizon
	$(BUILD)/sampling
	$(BUILD)/scatter
	$(BUILD)/sun
	$(BUILD)/lens
	$<
$(BUILD)/readback: $(BUILD)/tests/readback.o $(BUILD)/engine/gpu.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
-include $(wildcard $(BUILD)/engine/*.d $(BUILD)/tests/*.d)
$(BUILD)/lens: $(BUILD)/tests/lens.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/sun: $(BUILD)/tests/sun.o $(BUILD)/engine/air.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/scatter: $(BUILD)/tests/scatter.o $(BUILD)/engine/air.o
	$(CXX) $(LDFLAGS) $^ -o $@
GLSL := $(if $(wildcard $(LOCAL)/bin/glslangValidator),$(LOCAL)/bin/glslangValidator,glslangValidator)
$(BUILD)/shaders/%.spv: shaders/%
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 -Ishaders --depfile $@.d $< -o $@
-include $(wildcard $(BUILD)/shaders/*.d)
GPU := $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/air.o
$(BUILD)/sampling: $(BUILD)/tests/sampling.o $(GPU) | $(BUILD)/shaders/probe.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
SKY := $(GPU) $(BUILD)/engine/sky.o $(BUILD)/engine/png.o
$(BUILD)/horizon: $(BUILD)/tests/horizon.o $(SKY) | $(BUILD)/shaders/horizon.comp.spv $(BUILD)/shaders/sky.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -o $@
$(BUILD)/import-dtm: $(BUILD)/tools/import-dtm.o
	$(CXX) $(LDFLAGS) $^ -ltiff -o $@
-include $(wildcard $(BUILD)/tools/*.d)
$(BUILD)/coast: $(BUILD)/tools/coast.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/compress: $(BUILD)/tools/compress.o $(BUILD)/engine/heights.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/heights: $(BUILD)/tests/heights.o $(BUILD)/engine/heights.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
GROUND := $(BUILD)/engine/heights.o $(BUILD)/engine/terrain.o
$(BUILD)/ground: $(BUILD)/tests/ground.o $(GROUND) $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/groundcheck.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/patches: $(BUILD)/tests/patches.o $(BUILD)/engine/patches.o $(GROUND)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
RELIEF := $(BUILD)/engine/ridge_light.o $(BUILD)/engine/cliff_exposure.o $(BUILD)/engine/outcrops.o $(BUILD)/engine/joint.o $(GROUND) $(BUILD)/engine/patches.o $(BUILD)/engine/relief.o
$(BUILD)/relief: $(BUILD)/tests/relief.o $(RELIEF) $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/terrain.vert.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
WAVES := $(BUILD)/engine/spectrum.o $(BUILD)/engine/waves.o
FFT := $(BUILD)/shaders/wave_filter.comp.spv $(BUILD)/shaders/waves_x.comp.spv $(BUILD)/shaders/waves_y.comp.spv
PLANE := $(BUILD)/engine/rotor.o $(BUILD)/engine/tail.o $(BUILD)/engine/foil.o $(BUILD)/engine/loft.o $(BUILD)/engine/wyvern.o
-include wyvern.mk
-include $(wildcard addons/*.mk)
RENDER := $(ADDON_OBJECTS) $(PLANE) $(BUILD)/engine/aircraft.o $(BUILD)/engine/lakes.o $(WAVES) $(BUILD)/engine/material.o $(BUILD)/engine/frames.o $(BUILD)/engine/shadow.o $(SKY) $(RELIEF) $(BUILD)/engine/renderer.o
SHADERS := $(addprefix $(BUILD)/shaders/,strips.comp.spv strips_end.comp.spv strips.vert.spv ridge_base.vert.spv ridge_strips.vert.spv) $(BUILD)/shaders/rear.comp.spv $(BUILD)/shaders/panorama.comp.spv $(ADDON_SHADERS) $(EXTRA_PLANE_SHADERS) $(addprefix $(BUILD)/shaders/,wyvern.vert.spv wyvern.frag.spv glazing.vert.spv glazing.frag.spv) $(BUILD)/shaders/crests.vert.spv $(FFT) $(BUILD)/shaders/mirror.comp.spv $(BUILD)/shaders/mist.comp.spv $(BUILD)/shaders/relief.comp.spv $(BUILD)/shaders/shadow.comp.spv $(addprefix $(BUILD)/shaders/,sky.comp.spv terrain.vert.spv land.comp.spv land_classify.comp.spv land_sky.comp.spv land_water.comp.spv land_terrain.comp.spv land_mixed.comp.spv print.comp.spv)
SHADERS += $(addprefix $(BUILD)/shaders/,air_boundary.comp.spv air_sectors.comp.spv air_incident.comp.spv)
$(BUILD)/look: $(BUILD)/tests/look.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/shadow: $(BUILD)/tests/shadow.o $(BUILD)/engine/shadow.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/shadow.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/cost: $(BUILD)/tests/cost.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/skyview: $(BUILD)/tests/skyview.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/relief.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/pack-material: $(BUILD)/tools/pack-material.o
	$(CXX) $(LDFLAGS) $^ -lzstd -ljpeg -o $@
$(BUILD)/stone: $(BUILD)/tests/stone.o $(BUILD)/engine/material.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(BUILD)/shaders/stonecheck.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/spectrum: $(BUILD)/tests/spectrum.o $(BUILD)/engine/spectrum.o
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/waves: $(BUILD)/tests/waves.o $(WAVES) $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(FFT)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
$(BUILD)/filter: $(BUILD)/tests/filter.o $(WAVES) $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o | $(FFT)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

check: $(BUILD)/rotation.ok
$(BUILD)/%.ok: $(BUILD)/%
	$<
	@touch $@
$(BUILD)/rotation: $(BUILD)/tests/rotation.o
	$(CXX) $(LDFLAGS) $^ -o $@
check: $(BUILD)/timeline.ok
$(BUILD)/timeline: $(BUILD)/tests/timeline.o
	$(CXX) $(LDFLAGS) $^ -o $@
check: $(BUILD)/wing.ok
$(BUILD)/wing: $(BUILD)/tests/wing.o
	$(CXX) $(LDFLAGS) $^ -o $@
check: $(BUILD)/separation.ok
$(BUILD)/separation: $(BUILD)/tests/separation.o
	$(CXX) $(LDFLAGS) $^ -o $@
check: $(BUILD)/forces.ok
$(BUILD)/forces: $(BUILD)/tests/forces.o
	$(CXX) $(LDFLAGS) $^ -o $@
check: $(BUILD)/controls.ok
$(BUILD)/controls: $(BUILD)/tests/controls.o
	$(CXX) $(LDFLAGS) $^ -o $@
check: $(BUILD)/trim.ok
$(BUILD)/trim: $(BUILD)/tests/trim.o
	$(CXX) $(LDFLAGS) $^ -o $@
check: $(BUILD)/rates.ok
$(BUILD)/rates: $(BUILD)/tests/rates.o
	$(CXX) $(LDFLAGS) $^ -o $@
FLIGHT := $(EXTRA_FLIGHT) $(BUILD)/engine/flight.o
check: $(BUILD)/turn.ok
$(BUILD)/turn: $(BUILD)/tests/turn.o $(FLIGHT)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/reference: $(BUILD)/tests/reference.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
check: $(BUILD)/lakes.ok
$(BUILD)/lakes: $(BUILD)/tests/lakes.o $(GROUND) $(BUILD)/engine/lakes.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
check: $(BUILD)/loft.ok
$(BUILD)/loft: $(BUILD)/tests/loft.o $(BUILD)/engine/loft.o
	$(CXX) $(LDFLAGS) $^ -o $@
check: $(BUILD)/wyvern.ok
$(BUILD)/wyvern: $(BUILD)/tests/wyvern.o $(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
check: $(BUILD)/foil.ok
$(BUILD)/foil: $(BUILD)/tests/foil.o $(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD)/enamel: $(BUILD)/tools/enamel.o
	$(CXX) $(LDFLAGS) $^ -lzstd -ljpeg -o $@

# Native and headless flights share camera, controls, trace and rendering.
GAME := $(addprefix $(BUILD)/engine/,journey.o recorder.o game.o trace.o devices.o flightdeck.o flightdecklayout.o flightdecktype.o telemetry.o film.o approach.o approach_track.o airfield_survey.o markings.o roadway.o height_mesh.o site.o traffic.o vehicles.o solar_pages.o sun_field.o stand.o traveler.o traveler_flight.o traveler_gear.o traveler_seat.o traveler_run.o)
GAME_SHADERS := $(addprefix $(BUILD)/shaders/,flightdeck.comp.spv flightdeck.native.comp.spv film.comp.spv approach.comp.spv height_mesh.vert.spv solar_ground.vert.spv solar_site.vert.spv solar_tree.vert.spv solar_tree.frag.spv solar_patch.vert.spv solar_patch.frag.spv solar_crown.vert.spv solar_resolve.comp.spv solar_share.comp.spv stand.comp.spv stand_prefix.comp.spv stand_emit.comp.spv stand.vert.spv stand.frag.spv canopy.vert.spv canopy.frag.spv airfield_props.vert.spv airfield_props.frag.spv traffic.vert.spv traffic.frag.spv traffic_shadow.vert.spv traffic_shadow.frag.spv wire.frag.spv traveler.vert.spv traveler.frag.spv)
# The packager needs exactly the shaders used by the game, including both maps.
.PHONY: runtime-shaders
runtime-shaders:
	@printf '%s\n' $(sort $(GAME_SHADERS) $(SHADERS))

$(BUILD)/fly: $(GAME) $(HOST) $(SOUND) $(RENDER) $(FLIGHT) | $(GAME_SHADERS) $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) $(SDL_LIBS) -lpng -lzstd -o $@
