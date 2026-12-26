SOUND := $(BUILD)/engine/sound.o $(BUILD)/engine/audio.o
check: $(BUILD)/soundmail.ok
$(BUILD)/soundmail: $(BUILD)/tests/soundmail.o
	$(CXX) $(LDFLAGS) $^ -pthread -o $@
$(BUILD)/audio: $(BUILD)/tests/audio.o $(SOUND)
	$(CXX) $(LDFLAGS) $^ -l:libSDL2-2.0.so.0 -o $@
check: $(BUILD)/audio.ok
$(BUILD)/sound: $(BUILD)/tests/sound.o $(BUILD)/engine/sound.o
	$(CXX) $(LDFLAGS) $^ -o $@
check: $(BUILD)/sound.ok
$(BUILD)/soundcost: $(BUILD)/tests/soundcost.o $(BUILD)/engine/sound.o
	$(CXX) $(LDFLAGS) $^ -o $@
