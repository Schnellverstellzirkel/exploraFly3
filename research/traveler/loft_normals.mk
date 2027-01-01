$(BUILD)/traveler-loft-test: $(BUILD)/research/traveler/loft_normals.o $(BUILD)/engine/traveler.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
-include $(BUILD)/research/traveler/loft_normals.d
