"""Private builds of the renderer for paired normal tests. Never writes engine/ or shaders/."""
from pathlib import Path
import sys


def rewrite(text, begin, replacement):
    if text.count(begin) != 1:
        raise ValueError(f"Expected a single {begin!r}")
    return text.replace(begin, replacement)


if __name__ == "__main__":
    path = Path(sys.argv[1])
    path.mkdir(parents=True, exist_ok=True)
    renderer = Path("engine/renderer.cpp").read_text()
    hpp = Path("engine/renderer.hpp").read_text()
    # Remove the optional production wiring from the temporary copy so
    # that the control and both candidates are rebuilt on equal terms.
    hpp = hpp.replace('#include "erosion_cache.hpp"\n', '')
    hpp = hpp.replace('    erosion::Cache erosionCache;\n', '')
    renderer = renderer.replace('    erosionCache.create(gpu, relief.heights, lakeMask, climate);\n', '')
    renderer = renderer.replace('    erosionCache.update(cmd, data.grid, meshLimits[1]);\n', '')
    renderer = renderer.replace(',\n                   slot(29, texture(erosionCache.atlas, gpu.repeat))', '')
    hpp = rewrite(hpp, '#include "frames.hpp"', '#include "frames.hpp"\n#include "erosion_cache.hpp"')
    hpp = rewrite(hpp, '    Relief relief;', '''    Relief relief;
    erosion::Cache erosionCache;
    Pass erosionDirect, erosionLocal, erosionSweep;
    bool erosionDirectional = false;
    int erosionFirst=0, erosionCount=1;''')
    renderer = rewrite(renderer, '    shade.compute(gpu, "land.comp",', '''    erosionCache.create(gpu, relief.heights, lakeMask, climate);
    auto illuminate = [&](Pass &pass, const char *shader) {
    pass.compute(gpu, shader,''')
    renderer = rewrite(renderer, 'slot(27, texture(plots, gpu.linear))', '''slot(27, texture(plots, gpu.linear)),
                   slot(29, texture(erosionCache.atlas, gpu.repeat))''')
    renderer = rewrite(renderer, '    shore.create(', '''
    };
    illuminate(shade, "erosion-BASE.land.comp");
    illuminate(erosionDirect, "erosion-DIRECT.land.comp");
    illuminate(erosionLocal, "erosion-CACHE.land.comp");
    illuminate(erosionSweep, "erosion-SWEEP.land.comp");
    shore.create(''')
    renderer = rewrite(renderer, '''    hdr.transition(cmd, storeOnly);
    shade.bind(cmd, frame, meshLimits);
    run(cmd, size);
    measure(timer, "land");''', '''    bool changed=erosionCache.update(cmd, data.grid, meshLimits[1]);
    measure(timer, changed ? "capture" : "stable");
    const Pass *passes[]={&shade, erosionDirectional ? &erosionLocal : &erosionDirect,
                          erosionDirectional ? &erosionSweep : &erosionLocal};
    const char *labels[]={"base","direct","local"};
    for (int i=0; i<erosionCount; ++i) {
        int mode=(i+erosionFirst)%3;
        hdr.transition(cmd, storeOnly);
        passes[mode]->bind(cmd, frame, meshLimits);
        run(cmd, size);
        measure(timer, labels[mode]);
    }''')
    (path / "renderer.cpp").write_text(renderer)
    (path / "renderer.hpp").write_text(hpp)
    (path / "views.hpp").write_text(Path("engine/views.hpp").read_text())
    land = Path("shaders/land.comp").read_text()
    binding = 'layout(binding=13) uniform sampler2D lakeMask;'
    land = rewrite(land, binding, "")
    land = rewrite(land, '#include "landscape.glsl"', binding + '\n#include "landscape.glsl"')
    source = Path("shaders/landscape.glsl").read_text()
    if "uniform sampler2DArray erosionAtlas;" in source:
        source = rewrite(source, '''#include "erosion_cache.glsl"
layout(binding=29) uniform sampler2DArray erosionAtlas;
''', '')
        a = source.index('#ifndef MIRRORED\n    // Keep ecological masks')
        b = source.index('    vec3 diffuse=cloudAmbient(', a)
        source = source[:a]+source[b:]
    source = rewrite(source, '#include "scene.glsl"', '''#include "scene.glsl"
#include "erosion_cache.glsl"
#ifdef EROSION_CACHE
layout(binding=29) uniform sampler2DArray erosionAtlas;
#endif''')
    source = rewrite(source, '    vec3 diffuse=cloudAmbient(', '''#ifndef EROSION_BASE
    if(dot(point,point)<320.*320.) {
    float pitch2=erosionPitch2(macro,view,lens.forward.xyz,rawFootprint);
#ifdef EROSION_CACHE
    g.normal=erosionCached(erosionAtlas,grid,point,shape.rg,macro,g.normal,pitch2);
#else
    float level=erosionLevel(grid,256.,length(point),pitch2);
    float weight=.65*erosionWeight(level,pitch2);
    g.normal=erosionNormal(heights,grid,lakeMask,point,macro,g.normal,weight);
#endif
    }
#endif
    vec3 diffuse=cloudAmbient(''')
    (path / "land.comp").write_text(land)
    (path / "landscape.glsl").write_text(source)
    # Optional comparison against a directional quadrature. Its depth
    # derivative shares the existing inverse-depth gather at the land hit.
    sweep = rewrite(source, '#include "erosion_cache.glsl"', '#include "erosion_filter.glsl"')
    sweep = rewrite(sweep, 'vec3 landscape(vec3 point,float h,float rawFootprint) {',
                    'vec3 landscape(vec3 point,float h,float rawFootprint,vec2 spread) {')
    sweep = rewrite(sweep,
                    'g.normal=erosionCached(erosionAtlas,grid,point,shape.rg,macro,g.normal,pitch2);',
                    'g.normal=erosionFiltered(erosionAtlas,grid,point,shape.rg,macro,g.normal,rawFootprint,spread);')
    extra = rewrite(land, '#include "landscape.glsl"', '#include "sweep.glsl"')
    extra = rewrite(extra, '        if(edge.water<1.) light=landscape(p,h,footprint);', '''        if(edge.water<1.) {
            vec2 spread=d<320.?erosionSpread(depthTex,nw,pixel,pitch,p.xy):vec2(0.);
            light=landscape(p,h,footprint,spread);
        }''')
    (path / "sweep.comp").write_text(extra)
    (path / "sweep.glsl").write_text(sweep)
