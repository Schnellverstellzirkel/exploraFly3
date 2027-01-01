"""Generate private measurement points in a copy of the current terrain pass.

No runtime source is changed. Each replacement must have exactly one site.
The generated replay samples the native HDR texture and the original pass
inputs, and writes only the extra measurement buffer.
"""

from pathlib import Path
import sys


def replace(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Update the colour probe for changed source around {old!r}")
    return text.replace(old, new)


def bindings():
    source = Path("engine/renderer.cpp").read_text()
    i = source.index("const std::initializer_list<Binding> landInputs =")
    i = source.index("{", i)
    j = source.index("};", i)
    source = 'replay.compute(gpu, "color.comp", ' + source[i:j]
    source = replace(source, 'output(hdr)', 'texture(hdr, gpu.nearest)')
    source = replace(source, 'slot(18, tileBuf)', 'slot(18, storage(report))')
    return source + '}, sizeof(Request));'


def shader():
    land = Path("shaders/landscape.glsl").read_text()
    lake = Path("shaders/water.glsl").read_text()
    cloud = Path("shaders/cloudview.glsl").read_text()
    render = Path("shaders/land.comp").read_text()
    output = 'layout(binding=4,rgba16f) uniform writeonly image2D result;'
    land = replace(land, output, """
layout(binding=4) uniform sampler2D measured;

struct Record {
    vec4 hdr, surface, air, trans, beam, diffuse, normal, context;
};
layout(binding=18,std430) writeonly buffer Reports { Record samples[]; };
Record qColor;
uint materialMode;
""")
    # Retain exactly the production operation order in surface. Compute the
    # direct fraction independently so that diffuse can also be recovered.
    land = replace(land, "    if(stand>0.){", """
    vec3 portion=g.albedo*beam*max(0.,dot(g.normal,sun.xyz))*response.x
                +direct.rgb*(litGround*g.specular);
    if(stand>0.){""")
    land = replace(land, "    }\n    return surface;", """
        portion=mix(portion,canopyBeam*crowns.beam,stand);
    }
    qColor.beam=vec4(portion,cloudLight(point.xy,h));
    qColor.diffuse=vec4(diffuse,shape.b);
    qColor.normal=vec4(g.normal,0.);
    qColor.context=vec4(g.snow,stand,groundLight(occlusion,cell),h);
    if(materialMode!=0u) {
        qColor.beam=vec4(g.albedo,g.specular);
        qColor.diffuse=vec4(macro,g.tundra);
        qColor.context.z=litGround;
        if(materialMode==2u){
            qColor.beam=vec4(ledgeLight(vec3(point.xy,h-grid.eye.z),plane,host.w,rawFootprint),
                             tangentVisibility(macro,g.normal,sun.xyz),host.w,fracture);
        } else if(materialMode==3u && region<=OLDEN){
            // The unfaded fine estimate lives in the original horizontal
            // chart. Exclude displaced sites when comparing the endpoints.
            qColor.hdr=landSurvey(cell,region);
            qColor.beam=vec4(broad,fracture);
            qColor.normal=subfacet(cell,broad,0.);
            qColor.context.z=rawFootprint;
        }
    }
    return surface;""")
    lake = replace(lake, '    vec3 surface=mix(body,skyReturn,f)+beam*specular;', """
    qColor.beam=vec4(skyReturn*f+beam*specular,cloudLight(p.xy,level));
    qColor.diffuse=vec4(skyFlux,viewSky);
    qColor.normal=vec4(n,0.);
    qColor.context=vec4(f,specular,airLight(occlusion,cell,level),level);
    vec3 surface=mix(body,skyReturn,f)+beam*specular;""")
    # Report the reflected component after foam coverage. Diffuse light
    # from bubbles stays with the body in the endpoint partition.
    lake = replace(lake, '        surface=mix(surface,foamLit,foam);', """
        qColor.beam.rgb=mix(qColor.beam.rgb,skyReturn*wetSpec,foam);
        surface=mix(surface,foamLit,foam);""")
    cloud = replace(cloud, '    light=mix(light,cloud,opacity);', """
    qColor.air.w=opacity;
    light=mix(light,cloud,opacity);""")
    render = replace(render, '#include "landscape.glsl"', land)
    render = replace(render, '#include "water.glsl"', lake)
    render = replace(render, '#include "cloudview.glsl"', cloud)
    render = replace(render, 'vec2 meshLimits;', 'vec2 meshLimits; uint probeStride; uint material;')
    render = replace(render, 'ivec2 dims=imageSize(result);',
                     'ivec2 dims=textureSize(measured,0);')
    render = replace(render, 'ivec2 pixel=ivec2(gl_GlobalInvocationID.xy);', """
    ivec2 sampleId=ivec2(gl_GlobalInvocationID.xy);
    int stepSize=int(probeStride);
    materialMode=material;
    ivec2 pixel=sampleId*stepSize+stepSize/2;""")
    render = replace(render, 'greaterThanEqual(pixel,dims)',
                     'greaterThanEqual(sampleId,dims/stepSize)')
    i = render.index('    if(options.y>.5) {')
    j = render.index('    float historyDistance=',i)
    render = render[:i]+"""
    qColor.hdr=texelFetch(measured,pixel,0);
    qColor.air=qColor.beam=qColor.diffuse=qColor.normal=qColor.context=vec4(0.);
    qColor.trans=vec4(1,1,1,0);
"""+render[j:]
    branch = '    } else {\n        vec3 p=ray*d;'
    render = replace(render, branch, '        qColor.surface=vec4(light,0.);\n'+branch)
    original = '        light=travel(scatter,through,(vec2(pixel)+.5)/vec2(dims),d,light);'
    render = replace(render, original, """
        qColor.surface=vec4(light,d);
        vec2 uv=(vec2(pixel)+.5)/vec2(dims);
        qColor.air.rgb=travel(scatter,through,uv,d,vec3(0));
        float depth=float(textureSize(through,0).z);
        float slice=(.5+(depth-1.)*sqrt(clamp(d/volumeRange,0.,1.)))/depth;
        qColor.trans=vec4(textureLod(through,vec3(uv,slice),0.).rgb,
                          edge.water<.5?1.:2.);
"""+original)
    render = replace(render, '    imageStore(result,pixel,vec4(light,axial));', """
    vec3 residual=abs(qColor.hdr.rgb-light);
    if(materialMode!=3u)qColor.normal.w=max(residual.r,max(residual.g,residual.b));
    samples[sampleId.x+sampleId.y*(dims.x/stepSize)]=qColor;""")
    return render


if __name__ == "__main__":
    print({"bindings": bindings, "shader": shader}[sys.argv[1]]())
