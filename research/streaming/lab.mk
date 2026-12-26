# Isolated shadow experiments. Invoke after the project Makefile.
streaming := research/streaming
streamingLink := $(BUILD)/engine/shadow.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(GROUND)
$(BUILD)/envelopes: $(BUILD)/$(streaming)/envelopes.o $(streamingLink)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
-include $(wildcard $(BUILD)/$(streaming)/*.d)
$(BUILD)/coverage: $(BUILD)/$(streaming)/coverage.o $(streamingLink)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@

# Use the normal shader loader. Each variant is a separate build artifact.
streamingShaders := $(BUILD)/shaders/stock.comp.spv
$(BUILD)/shaders/stock.comp.spv: $(streaming)/baseline/shadow.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 --depfile $@.d $< -o $@
define streamingShader
streamingShaders += $(BUILD)/shaders/$(1).comp.spv
$(BUILD)/shaders/$(1).comp.spv: $(streaming)/$(2).comp
	@mkdir -p $$(@D)
	@$$(GLSL) -V --target-env vulkan1.2 -Ishaders -I$(streaming) $(3) --depfile $$@.d $$< -o $$@
endef
define streamingFormat
$$(eval $$(call streamingShader,scan$(1),sweep,-DFORMAT=$(1)))
$$(eval $$(call streamingShader,wave$(1),sweep,-DFORMAT=$(1) -DWAVE))
endef
define streamingReceiver
$$(eval $$(call streamingShader,probe$(1),probe,-DFORMAT=$(1)))
$$(eval $$(call streamingShader,costLand$(1),probe,-DFORMAT=$(1) -DCOST))
$$(eval $$(call streamingShader,costAir$(1),probe,-DFORMAT=$(1) -DCOST -DSKY))
endef
$(foreach i,0 1 2 3 4,$(eval $(call streamingFormat,$(i))))
$(foreach k,1 2 8,$(eval $(call streamingShader,waveK$(k),sweep,-DFORMAT=4 -DWAVE -DK=$(k))))
$(eval $(call streamingShader,sharedK2,sweep,-DFORMAT=4 -DK=2 -DLANES=128))
$(eval $(call streamingShader,ocean,sweep,-DFORMAT=5 -DK=1 -DWAVE))
$(eval $(call streamingShader,oceanShared,sweep,-DFORMAT=5 -DK=1 -DLANES=128))
$(eval $(call streamingShader,sharedK1,sweep,-DFORMAT=5 -DK=1 -DLANES=256))
$(foreach i,0 1 2 3 4 5 6 7,$(eval $(call streamingReceiver,$(i))))
streamingShaders += $(BUILD)/shaders/proposed.comp.spv
scanControls := $(BUILD)/shaders/scanBinary.comp.spv $(BUILD)/shaders/scanHint.comp.spv
streamingShaders += $(scanControls)
$(scanControls): shaders/shadow.comp $(streaming)/schedules.py
	@mkdir -p $(@D)
	@python3 $(streaming)/schedules.py $< $(@:.spv=)
	@$(GLSL) -V --target-env vulkan1.2 $(@:.spv=) -o $@
$(BUILD)/shaders/proposed.comp.spv: shaders/shadow.comp
	@mkdir -p $(@D)
	@$(GLSL) -V --target-env vulkan1.2 --depfile $@.d $< -o $@
.PHONY: streaming-shaders
streaming-shaders: $(streamingShaders)
$(BUILD)/streaming: $(BUILD)/$(streaming)/lab.o $(BUILD)/engine/frames.o $(streamingLink) | $(streamingShaders)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/sun-disc: $(BUILD)/$(streaming)/horizon.o
	$(CXX) $(LDFLAGS) $^ -o $@

$(foreach i,8 9 10,$(eval $(call streamingReceiver,$(i))))
$(BUILD)/$(streaming)/cells.o: $(streaming)/lab.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DRECEIVER_CELLS -MMD -MP -c $< -o $@
$(BUILD)/cells: $(BUILD)/$(streaming)/cells.o $(BUILD)/engine/frames.o $(streamingLink) | $(streamingShaders)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@

$(BUILD)/seams: $(BUILD)/$(streaming)/seams.o $(streamingLink) | $(BUILD)/shaders/shadow.comp.spv $(BUILD)/shaders/probe7.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@

$(foreach i,11 12 13 14,$(eval $(call streamingReceiver,$(i))))
$(BUILD)/$(streaming)/receivers.o: $(streaming)/lab.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DRECEIVER_COST -MMD -MP -c $< -o $@
$(BUILD)/receivers: $(BUILD)/$(streaming)/receivers.o $(BUILD)/engine/frames.o $(streamingLink) | $(streamingShaders)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@
$(BUILD)/stats: $(BUILD)/$(streaming)/stats.o $(BUILD)/engine/gpu.o
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@
