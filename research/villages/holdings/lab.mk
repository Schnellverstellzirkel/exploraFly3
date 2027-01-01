-include $(wildcard $(BUILD)/research/villages/holdings/*.d)
$(BUILD)/holdings-fit: $(BUILD)/research/villages/holdings/fit.o
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD)/holdings-check: $(BUILD)/research/villages/holdings/check.o $(GROUND) \
        $(addprefix $(BUILD)/engine/,villages.o villages_clearance.o crowns-pages.o crowns.o \
        lanes.o survey.o lakes.o gpu.o pass.o)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
