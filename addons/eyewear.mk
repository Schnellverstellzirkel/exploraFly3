$(BUILD)/eyewear: $(BUILD)/tests/eyewear.o
	$(CXX) $(LDFLAGS) $^ -o $@

.PHONY: check-eyewear
check-eyewear: $(BUILD)/eyewear
	$(BUILD)/eyewear
check: check-eyewear
