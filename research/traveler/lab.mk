TRAVELER := $(addprefix $(BUILD)/engine/,frames.o optics.o camera_pipeline.o approach.o approach_track.o airfield_survey.o markings.o roadway.o height_mesh.o site.o traffic.o vehicles.o solar_pages.o sun_field.o stand.o branches.o branches_atlas.o bough_atlas.o traveler.o)
TRAVELER_SHADERS := $(SHADERS) $(addprefix $(BUILD)/shaders/,approach.comp.spv height_mesh.vert.spv solar_ground.vert.spv solar_site.vert.spv solar_tree.vert.spv solar_tree.frag.spv solar_patch.vert.spv solar_patch.frag.spv solar_crown.vert.spv solar_resolve.comp.spv solar_share.comp.spv stand.comp.spv stand_prefix.comp.spv stand_emit.comp.spv stand.vert.spv stand.frag.spv canopy.vert.spv canopy.frag.spv airfield_props.vert.spv airfield_props.frag.spv traffic.vert.spv traffic.frag.spv traffic_shadow.vert.spv traffic_shadow.frag.spv wire.frag.spv traveler.vert.spv traveler.frag.spv)
$(BUILD)/traveler-probe: $(BUILD)/research/traveler/preview.o $(TRAVELER) $(SKY) | $(TRAVELER_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/traveler/preview.d

$(BUILD)/traveler-timing: $(BUILD)/research/traveler/timing.o $(BUILD)/engine/telemetry.o $(TRAVELER) $(SKY) | $(TRAVELER_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/traveler/timing.d

$(BUILD)/survey-surface: $(BUILD)/research/traveler/surface.o $(BUILD)/engine/height_mesh.o $(BUILD)/engine/airfield_survey.o $(BUILD)/engine/roadway.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
-include $(BUILD)/research/traveler/surface.d

$(BUILD)/survey-traffic: $(BUILD)/research/traveler/traffic.o $(addprefix $(BUILD)/engine/,traffic.o height_mesh.o airfield_survey.o roadway.o)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
-include $(BUILD)/research/traveler/traffic.d

$(BUILD)/survey-light: $(BUILD)/research/traveler/solar.o $(TRAVELER) $(SKY) | $(TRAVELER_SHADERS) $(BUILD)/shaders/solarcheck.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/traveler/solar.d

$(BUILD)/survey-crossing: $(BUILD)/research/traveler/crossing.o $(BUILD)/engine/film.o $(TRAVELER) $(SKY) | $(TRAVELER_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/traveler/crossing.d

$(BUILD)/survey-progressive: $(BUILD)/research/traveler/progressive.o $(BUILD)/engine/height_mesh.o $(BUILD)/engine/airfield_survey.o $(BUILD)/engine/roadway.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
-include $(BUILD)/research/traveler/progressive.d

$(BUILD)/survey-header: $(BUILD)/research/traveler/header.o $(BUILD)/engine/traveler.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
-include $(BUILD)/research/traveler/header.d

$(BUILD)/survey-windscreen: $(BUILD)/research/traveler/windscreen.o $(GPU) | $(BUILD)/shaders/windcheck.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
-include $(BUILD)/research/traveler/windscreen.d
-include $(BUILD)/shaders/windcheck.comp.spv.d

$(BUILD)/survey-markings: $(BUILD)/research/traveler/markings.o $(BUILD)/engine/markings.o $(GPU) | $(BUILD)/shaders/markcheck.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
-include $(BUILD)/research/traveler/markings.d
-include $(BUILD)/shaders/markcheck.comp.spv.d

$(BUILD)/survey-exterior: $(BUILD)/research/traveler/exterior.o $(BUILD)/engine/traveler.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
-include $(BUILD)/research/traveler/exterior.d

$(BUILD)/survey-azimuth: $(BUILD)/research/traveler/azimuth.o $(GPU) | $(BUILD)/shaders/azimuthcheck.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
-include $(BUILD)/research/traveler/azimuth.d
-include $(BUILD)/shaders/azimuthcheck.comp.spv.d

$(BUILD)/survey-planes: $(BUILD)/research/traveler/planes.o $(GPU) | $(BUILD)/shaders/solar_resolve.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
-include $(BUILD)/research/traveler/planes.d

$(BUILD)/survey-motion: $(BUILD)/research/traveler/motion.o $(addprefix $(BUILD)/engine/,approach_track.o height_mesh.o airfield_survey.o roadway.o)
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
-include $(BUILD)/research/traveler/motion.d

$(BUILD)/survey-load: $(BUILD)/research/traveler/load.o $(BUILD)/engine/approach_track.o
	$(CXX) $(LDFLAGS) $^ -o $@
-include $(BUILD)/research/traveler/load.d

$(BUILD)/survey-order: $(BUILD)/research/traveler/order.o $(TRAVELER) $(SKY) | $(TRAVELER_SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/traveler/order.d

$(BUILD)/survey-receivers: $(BUILD)/research/traveler/receivers.o $(BUILD)/engine/traveler.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
-include $(BUILD)/research/traveler/receivers.d
