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
    hpp = rewrite(hpp, '#include "frames.hpp"', '#include "frames.hpp"\n#include "erosion_cache.hpp"')
    hpp = rewrite(hpp, '    Relief relief;', '''    Relief relief;
    erosion::Cache erosionCache;
    Pass erosionDirect, erosionLocal;
    int erosionFirst=0, erosionCount=1;''')
    renderer = rewrite(renderer, '    shade.compute(gpu, "land.comp",', '''    erosionCache.create(gpu, relief.heights, lakeMask, climate);
    auto illuminate = [&](Pass &pass, const char *shader) {
    pass.compute(gpu, shader,''')
    renderer = rewrite(renderer, 'slot(27, texture(plots, gpu.linear))', '''slot(27, texture(plots, gpu.linear)),
                   slot(29, texture(erosionCache.atlas, gpu.repeat))''')
    renderer = rewrite(renderer, '    shore.create(', '''
    };
    illuminate(shade, "land.comp");
    illuminate(erosionDirect, "erosion-DIRECT.land.comp");
    illuminate(erosionLocal, "erosion-CACHE.land.comp");
    shore.create(''')
    renderer = rewrite(renderer, '''    hdr.transition(cmd, storeOnly);
    shade.bind(cmd, frame, meshLimits);
    run(cmd, size);
    measure(timer, "land");''', '''    bool changed=erosionCache.update(cmd, data.grid, meshLimits[1]);
    measure(timer, changed ? "capture" : "stable");
    const Pass *passes[]={&shade, &erosionDirect, &erosionLocal};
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
    source = rewrite(source, '#include "scene.glsl"', '''#include "scene.glsl"
#include "erosion_cache.glsl"
#ifdef EROSION_CACHE
layout(binding=29) uniform sampler2DArray erosionAtlas;
#endif''')
    source = rewrite(source, '    vec3 diffuse=cloudAmbient(', '''    if(dot(point,point)<320.*320.) {
    float pitch2=erosionPitch2(macro,view,lens.forward.xyz,rawFootprint);
#ifdef EROSION_CACHE
    g.normal=erosionCached(erosionAtlas,grid,point,shape.rg,macro,g.normal,pitch2);
#else
    float level=erosionLevel(grid,256.,length(point),pitch2);
    float weight=.65*erosionWeight(level,pitch2);
    g.normal=erosionNormal(heights,grid,lakeMask,point,macro,g.normal,weight);
#endif
    }
    vec3 diffuse=cloudAmbient(''')
    (path / "land.comp").write_text(land)
    (path / "landscape.glsl").write_text(source)
