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
$(control)/receivers: $(SHADERS) $(baseline)/shadow.comp $(baseline)/shadow.glsl
	@mkdir -p $(control)/shaders $(control)/src
	@cp shaders/*.glsl $(control)/src/
	@cp $(baseline)/shadow.glsl $(control)/src/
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
