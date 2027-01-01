"""Produce isolated benchmark shader sources. The game files are read only."""
from pathlib import Path
import sys


def substitute(text, old, new):
    assert text.count(old) == 1, f'Expected one shader statement: {old}'
    return text.replace(old, new)


terrain = '#include "landscape.glsl"'
kind, output = sys.argv[1:]
if kind == 'bindings':
    import re
    cpp = Path('engine/renderer.cpp').read_text()
    text = ''
    for name in ('mist', 'reflection', 'shade'):
        if name == 'reflection' and 'auto illumination =' in cpp:
            lam = cpp.split('auto illumination =', 1)[1]
            code = lam.split('pass.compute(', 1)[1].split(');', 1)[0]
            code = code.replace('gpu, shader,', 'gpu, name,')
            code = re.sub(r'\bsurface\b', 'texture(mirrorZ, gpu.nearest)', code)
            code = re.sub(r'\bplanar\b', 'true', code)
            code = re.sub(r'levels\[(\d)\]\.target\(target, \d\)', r'mip(\1)', code)
        else:
            code = cpp.split('    ' + name + '.compute(', 1)[1].split(');', 1)[0]
        code = re.sub('gpu, "[a-z]+.comp",', 'gpu, name,', code)
        if name == 'reflection':
            code = re.sub(r'mirrorMips\[(\d)\]\.target\(mirror, \d\)', r'mip(\1)', code)
            assert '.target(' not in code
            code = code.rstrip().removesuffix('}')+''',
                slot(26,texture(sky.direct,gpu.linear)),
                slot(27,texture(sky.indirect,gpu.linear)),
                slot(28,texture(medium?*medium:scatter,gpu.linear))}'''
        extra = ',const Image*medium=nullptr' if name == 'reflection' else ''
        text += ('void build_' + name +
                 '(const Gpu &gpu, Pass &out, const char*name'+extra+'){\n'
                 'auto scene=uniform(uniforms,uniforms.size/framesInFlight);\n'
                 'out.compute(' + code + ');\n}\n')
elif kind in ('gas', 'surface'):
    text = Path('shaders/landscape.glsl').read_text()
    text = substitute(text, 'vec3 landscape(vec3 point,float h,float rawFootprint)',
                      'vec3 landscape(vec3 point,float h,float rawFootprint,vec3 view)')
    text = substitute(text, 'vec3 view=-normalize(point);', '')
    if kind == 'surface':
        text = substitute(text, 'float rawFootprint,vec3 view)',
                          'float rawFootprint,vec3 view,vec3 incident,vec3 diffuseSky)')
        text = substitute(text, 'float clearSky;', 'float clearSky=1.;')
        text = substitute(text, 'cloudAmbient(point.xy,h,clearSky)', 'diffuseSky')
        text = substitute(text, 'cloudLight(point.xy,h)', '1.')
        text = text.replace('direct.rgb', 'incident')
elif kind == 'mirror':
    text = Path('shaders/mirror.comp').read_text()
    text = substitute(text, terrain, terrain + '''
#include "segment.glsl"
#include "packed.glsl"
layout(binding=26) uniform sampler2D beamLut;
layout(binding=27) uniform sampler2D bounceLut;
layout(binding=28) uniform sampler3D reflectedAir;
vec3 reach(vec2 uv,vec3 ray,float distance,vec3 L) {
#if SEGMENT_STEPS==0
    PackedPath p=packedReflection(reflectedAir,uv,distance,ray);
#else
    float start=max(0.,(grid.eye.z-options.z)/max(ray.z,.0001));
    FiniteAir p=reflectedSegment(beamLut,bounceLut,occlusion,ray,
                                 start*.001,distance*.001,SEGMENT_STEPS);
#endif
    return p.light+p.through*L;
}''')
    text = substitute(text, 'float z=texelFetch(depthTex,pixel,0).x;',
                      'ivec2 selected=pixel;\n    float z=texelFetch(depthTex,pixel,0).x;')
    text = substitute(text, 'z=neighbor;ray=q;', 'z=neighbor;ray=q;selected=samplePx;')
    a = text.index('        float segment=')
    b = text.index('\n    }', a)
    text = text[:a] + '''        light=reach((vec2(selected)+.5)/vec2(dims),ray,d,light);''' + text[b:]
    cloud = Path('shaders/cloudview.glsl').read_text()
    a = cloud.index('    float segment=')
    b = cloud.index('#else', a)
    cloud = cloud[:a] + '''    cloud=reach(uv,ray,d,cloud);
''' + cloud[b:]
    text = substitute(text, '#include "cloudview.glsl"', cloud)
elif kind == 'land':
    text = Path('shaders/land.comp').read_text()
    text = substitute(text, terrain, terrain + '\n#include "packed.glsl"')
    text = substitute(text, 'layout(binding=9) uniform sampler3D through;', '')
    text = substitute(text, 'light=travel(scatter,through,(vec2(pixel)+.5)/vec2(dims),d,light);',
                      '''PackedPath medium=packedPath(scatter,(vec2(pixel)+.5)/vec2(dims),d,ray.z);
        light=medium.light+medium.through*light;''')
    cloud = Path('shaders/cloudview.glsl').read_text()
    cloud = substitute(cloud, 'cloud=travel(scatter,through,uv,d,cloud);',
                       '''PackedPath medium=packedPath(scatter,uv,d,ray.z);
    cloud=medium.light+medium.through*cloud;''')
    text = substitute(text, '#include "cloudview.glsl"', cloud)
elif kind == 'shared':
    text = Path('shaders/mist.comp').read_text()
    a = text.index('        // Slight,')
    b = text.index('        vec3 source=', a)
    text = text[:a] + '''        float betaM=mie*m;
        vec3 sigma=betaR+mieLoss*m+ozone*max(0.,1.-abs(h-25.)/15.);
''' + text[b:]
elif kind in ('shoreflora', 'villages'):
    text = Path('shaders/'+kind+'.frag').read_text()
    extra_air = '#include "air.glsl"\n' if kind == 'shoreflora' else ''
    text = substitute(text, '#include "mist.glsl"', extra_air + '''#include "mist.glsl"
#include "packed.glsl"
vec3 packedTravel(sampler3D volume,vec2 uv,float d,vec3 rgb) {
    vec3 ray=viewRay(lens,uv*2.-1.);
    PackedPath medium=packedPath(volume,uv,d,ray.z);
    return medium.light+medium.through*rgb;
}
#define travel(s,t,u,d,c) packedTravel(s,u,d,c)''')
else:
    raise ValueError(kind)
Path(output).write_text(text)
