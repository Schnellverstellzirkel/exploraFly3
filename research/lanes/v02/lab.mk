# Pair with the main Makefile and research/lanes/lab.mk only for experiments.
LANES_NEXT := .cache/lanes/v02
$(LANES_NEXT)/build.cpp: research/lanes/build.cpp research/lanes/v02/pack.patch
	@mkdir -p $(@D)
	patch --batch --silent --output=$@ $^
$(BUILD)/lanes-v02.o: $(LANES_NEXT)/build.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(BUILD)/lanes-v02: $(BUILD)/lanes-v02.o $(GROUND) $(BUILD)/engine/gpu.o $(BUILD)/engine/lanes.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
