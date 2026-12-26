# Opt-in experiments only. Invoke after the project Makefile.
HYDRO_SCENE := $(BUILD)/engine/journey.o $(BUILD)/engine/trace.o $(FLIGHT) $(SOUND) $(RENDER)
$(BUILD)/hydroedge-basins: $(BUILD)/tests/hydroedge_basins.o $(GROUND) $(BUILD)/engine/lakes.o
	$(CXX) $(LDFLAGS) $^ -lzstd -o $@
$(BUILD)/hydroedge-intersection: $(BUILD)/tests/hydroedge_intersection.o $(HYDRO_SCENE)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) $(SDL_LIBS) -lpng -lzstd -o $@
HYDRO_SPV := $(addprefix $(BUILD)/shaders/hydroedge_,probe.comp.spv base.comp.spv test.comp.spv oracle.comp.spv)
.PHONY: hydroedge-check
hydroedge-check: $(BUILD)/hydroedge
	@for shader in $(HYDRO_SPV) $(BUILD)/shaders/terrain.vert.spv; do spirv-val --target-env vulkan1.2 "$$shader" || exit 1; done
$(BUILD)/hydroedge: $(BUILD)/tests/hydroedge.o $(RELIEF) $(BUILD)/engine/lakes.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/frames.o | $(HYDRO_SPV) $(BUILD)/shaders/terrain.vert.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@

.PHONY: hydroedge-shading-check
hydroedge-shading-check: $(BUILD)/hydroedge-shading
	@for shader in $(BUILD)/shaders/hydroedge_point.comp.spv $(BUILD)/shaders/land.comp.spv $(BUILD)/shaders/crests.vert.spv; do \
	    spirv-val --target-env vulkan1.2 "$$shader" || exit 1; \
	    actual=$$(spirv-dis "$$shader" | awk '/OpDecorate .* Binding / {print $$4}' | sort -n | paste -sd,); \
	    case "$$shader" in \
	      */crests.vert.spv) expected=0,1,22,24 ;; \
	      *) expected=0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,20,21,22,23,24,25,26,27,28 ;; \
	    esac; \
	    test "$$actual" = "$$expected" || \
	      { echo "$$shader descriptor change $$actual, check tests/hydroedge_shading.cpp" >&2; exit 1; }; \
	    if test "$$shader" = "$(BUILD)/shaders/hydroedge_point.comp.spv" && \
	      spirv-dis "$$shader" | grep -q 'OpVariable .* PushConstant'; then \
	      echo "Point comparator now uses push constants, check tests/hydroedge_shading.cpp" >&2; exit 1; \
	    fi; \
	    if test "$$shader" = "$(BUILD)/shaders/land.comp.spv" && \
	      ! spirv-dis "$$shader" | grep -q 'OpVariable .* PushConstant'; then \
	      echo "Missing main-view mesh constants in land.comp" >&2; exit 1; \
	    fi; \
	done
$(BUILD)/hydroedge-shading: $(BUILD)/tests/hydroedge_shading.o $(HYDRO_SCENE) | $(SHADERS) $(BUILD)/shaders/hydroedge_point.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) $(SDL_LIBS) -lpng -lzstd -o $@
