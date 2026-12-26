$(BUILD)/head: $(BUILD)/tests/head.o
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD)/eyewear: $(BUILD)/tests/eyewear.o
	$(CXX) $(LDFLAGS) $^ -o $@

.PHONY: check-eyewear
check-eyewear: $(BUILD)/eyewear $(BUILD)/head
	$(BUILD)/eyewear
	$(BUILD)/head
check: check-eyewear
