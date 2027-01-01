-include $(wildcard $(BUILD)/research/villages/holdings/*.d)
$(BUILD)/holdings-fit: $(BUILD)/research/villages/holdings/fit.o
	$(CXX) $(LDFLAGS) $^ -o $@
