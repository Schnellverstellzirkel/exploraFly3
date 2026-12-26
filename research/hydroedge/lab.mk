# Opt-in experiments only. Invoke after the project Makefile.
HYDRO_SPV := $(addprefix $(BUILD)/shaders/hydroedge_,probe.comp.spv base.comp.spv test.comp.spv oracle.comp.spv)
.PHONY: hydroedge-check
hydroedge-check: $(BUILD)/hydroedge
	@for shader in $(HYDRO_SPV) $(BUILD)/shaders/terrain.vert.spv; do spirv-val --target-env vulkan1.2 "$$shader" || exit 1; done
$(BUILD)/hydroedge: $(BUILD)/tests/hydroedge.o $(RELIEF) $(BUILD)/engine/lakes.o $(BUILD)/engine/gpu.o $(BUILD)/engine/pass.o $(BUILD)/engine/frames.o | $(HYDRO_SPV) $(BUILD)/shaders/terrain.vert.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lzstd -o $@

.PHONY: hydroedge-shading-check
hydroedge-shading-check: $(BUILD)/hydroedge-shading
	@for shader in $(BUILD)/shaders/land.comp.spv $(BUILD)/shaders/hydroedge_land.comp.spv $(BUILD)/shaders/crests.vert.spv; do \
	    spirv-val --target-env vulkan1.2 "$$shader" || exit 1; \
	    actual=$$(spirv-dis "$$shader" | awk '/OpDecorate .* Binding / {print $$4}' | sort -n | paste -sd,); \
	    case "$$shader" in \
	      */crests.vert.spv) expected=0,1,22,24 ;; \
	      *) expected=0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,17,20,21,22,23,24,25,26,27 ;; \
	    esac; \
	    test "$$actual" = "$$expected" || \
	      { echo "$$shader descriptor change $$actual, check tests/hydroedge_shading.cpp" >&2; exit 1; }; \
	done
$(BUILD)/hydroedge-shading: $(BUILD)/tests/hydroedge_shading.o $(RENDER) | $(SHADERS) $(BUILD)/shaders/hydroedge_land.comp.spv
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -lpng -lzstd -o $@
