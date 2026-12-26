# Private checks, loaded after the main Makefile.
$(BUILD)/empennage: $(BUILD)/tests/empennage.o $(BUILD)/engine/empennage.o $(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@

# Build temporary instrumentation from the live aircraft and camera tool.
# Both index streams use an identical vertex buffer and original shaders.
EMP_TEST := .cache/empennage
$(BUILD)/$(EMP_TEST)/views.o $(BUILD)/$(EMP_TEST)/wyvern.o: CPPFLAGS+= -Itests
$(EMP_TEST)/wyvern.cpp: engine/wyvern.cpp research/empennage/lab.mk
	@mkdir -p $(@D)
	@sed -e '1i#include "empennage-pair.hpp"' \
	    -e 's/ empennage(b);/ recordFittings(b);/' \
	    -e '/b\.transparent = b\.indices\.size();/a\    appendControl(b);' $< > $@
	@grep -q 'recordFittings(b);' $@ && grep -q 'appendControl(b);' $@
$(EMP_TEST)/views.cpp: tests/wyvern-shot.cpp research/empennage/lab.mk
	@mkdir -p $(@D)
	@sed -e '/{"tail",/a\                            {"doors", {800, 500}, {0,-5.58,-.50}, 65, 50, 2.45, 37},\n                            {"hook", {720, 480}, {0,-6.76,-.34}, 96, 7, .85, 32},\n                            {"link", {800, 500}, {-.98,-6.57,.344}, 7, -26, 1.49, 40},\n                            {"aft", {800, 500}, {0,-6.02,.58}, 21, 21, 5.4, 38},\n                            {"rudder", {720,480}, {0,-6.49,1.27}, 58, -7, 2.25, 42},' \
	  -e '1i#include "empennage-pair.hpp"' -e '/^void timing(/,/^}$$/d' \
	  -e 's/timing(gpu,/timeFittings(gpu,/' \
	  -e '/{"flight",/a\                            {"registered", {648,564}, {}, 0, 0, 1, 20},\n                            {"portphoto", {1229,434}, {}, 0, 0, 1, 20},' \
	  -e '/Gpu gpu;/i\    if(view->name=="registered" || view->name=="portphoto") registeredCamera(scene);' $< > $@
$(BUILD)/empennage-shot: $(BUILD)/$(EMP_TEST)/views.o $(BUILD)/$(EMP_TEST)/wyvern.o $(BUILD)/tests/empennage-pair.o $(filter-out $(BUILD)/engine/wyvern.o,$(RENDER)) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(wildcard $(BUILD)/$(EMP_TEST)/*.d)

$(BUILD)/empennage-motion: $(BUILD)/tests/empennage-motion.o $(PLANE) $(GPU) | $(BUILD)/shaders/empennage-motion.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
