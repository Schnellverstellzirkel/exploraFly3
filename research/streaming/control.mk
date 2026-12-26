# Link the same renderer objects twice. Use the previous shadow texture
# layout and compile only affected receivers in the second executable.
control := $(BUILD)/control
baseline := research/streaming/baseline
$(control)/shadow.o: engine/shadow.cpp engine/shadow.hpp
	@mkdir -p $(@D)
	@grep -q VK_FORMAT_R32_SFLOAT $<
	@sed s/VK_FORMAT_R32_SFLOAT/VK_FORMAT_R16G16B16A16_SFLOAT/ $< > $(@D)/shadow.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $(@D)/shadow.cpp -o $@
-include $(control)/shadow.d
# Cabin bounds use both edges of the previous RGBA16F representation.
# The baseline air test compares z+.7 with [edge.x-1.6, edge.y+1.6].
$(control)/receivers: $(SHADERS) $(baseline)/shadow.comp $(baseline)/shadow.glsl research/streaming/control.mk
	@mkdir -p $(control)/shaders $(control)/src
	@cp shaders/*.glsl $(control)/src/
	@cp $(baseline)/shadow.glsl $(control)/src/
	@sed -i '/uvec4 q=floatBitsToUint(textureGather(occlusion,uv,0));/,/vec4 low=c-r,high=c+r;/c\    vec4 low=textureGather(occlusion,uv,0)-2.3,high=textureGather(occlusion,uv,1)+.9;' $(control)/src/cockpit_flood.glsl
	@$(GLSL) -V --target-env vulkan1.2 $(baseline)/shadow.comp -o $(control)/shaders/shadow.comp.spv
	@set -e; for target in $(SHADERS); do \
		name=$$(basename "$$target" .spv); \
		out="$(control)/shaders/$$name.spv"; \
		if [ "$$name" = shadow.comp ]; then continue; fi; \
		if grep -q 'shadow.glsl' "$$target.d"; then \
			cp "shaders/$$name" "$(control)/src/$$name"; \
			$(GLSL) -V --target-env vulkan1.2 -I$(control)/src -Ishaders "$(control)/src/$$name" -o "$$out"; \
		else cp "$$target" "$$out"; fi; \
	done
	@touch $@
$(control)/cost: $(BUILD)/tests/cost.o $(filter-out $(BUILD)/engine/shadow.o,$(RENDER)) $(control)/shadow.o | $(control)/receivers
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
$(BUILD)/pairs: $(BUILD)/research/streaming/pairs.o $(RENDER) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(BUILD)/research/streaming/pairs.d
