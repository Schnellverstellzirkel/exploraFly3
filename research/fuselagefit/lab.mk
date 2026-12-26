# Optional offline measurement tools. Include after the project's Makefile.
$(BUILD)/fuselagefit: $(BUILD)/research/fuselagefit/mesh.o $(PLANE)
	$(CXX) $(LDFLAGS) $^ -o $@
$(BUILD)/profile.so: research/fuselagefit/profile.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -fPIC -shared $< -o $@

# Optional visual inspection through the ordinary game lens and renderer.
$(BUILD)/fuselage-shot: $(BUILD)/research/fuselagefit/match.o $(RENDER) $(FLIGHT) | $(SHADERS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
-include $(wildcard $(BUILD)/research/fuselagefit/*.d)
