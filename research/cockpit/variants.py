"""Produce experimental shader copies without production preprocessor switches."""
import pathlib
import sys

name, path = sys.argv[1:]
src = pathlib.Path('shaders')
stage = name.startswith('stage') or name=='vcloud'
source = 'cockpit.frag' if stage or name == 'legacy' else 'panel.frag'
shader = (src / source).read_text().replace(
    '#include "cockpit_surface.glsl"', (src/'cockpit_surface.glsl').read_text())
for header in ('cockpit_dials.glsl', 'cockpit_finish.glsl', 'cockpit_lights.glsl'):
    shader = shader.replace(f'#include "{header}"', (src/header).read_text())

# Standalone seat diagnostics have no upholstery texture. The comparative
# pipelines do, so all of them must include the same hide response.
if source == 'cockpit.frag':
    seat=(src/'seat_fabric.glsl').read_text().replace('#ifdef PANEL_STAGE','#if 1')
    shader=shader.replace('#include "seat_fabric.glsl"',seat)


def replace(a, b):
    global shader
    assert shader.count(a) == 1, (name,a)
    shader = shader.replace(a,b)


if path.endswith('.vert'):
    assert stage
    vertex=(src/'wyvern.vert').read_text()
    if '#include "aircraft_vertex.glsl"' in vertex:
        vertex=vertex.replace('#include "aircraft_vertex.glsl"',(src/'aircraft_vertex.glsl').read_text())
    prefix='''
#include "shadow.glsl"
#define CLOUD_LIGHT_BINDING 5
#include "cloudlight.glsl"
layout(binding=3) uniform sampler2D occlusion;
layout(location=6) out vec4 exteriorFlux;
'''
    gate='cloudLight(relative.xy,z)'
    if name=='stagegate':
        gate+='*airLight(occlusion,gridPoint(grid,relative.xy),z)'
    extra='    float z=grid.eye.z+relative.z;\n    exteriorFlux=vec4(cloudAmbient(relative.xy,z),'+gate+');'
    if name=='stageprofile':
        prefix+='layout(location=7) out vec2 terrainSignal;\n'+pathlib.Path('research/cockpit/penumbra.glsl').read_text()
        extra+='\n    terrainSignal=penumbra(relative);'
    if name=='stagetight':
        prefix+='layout(location=7) out float terrainGate;\n'
        extra+='\n    terrainGate=airLight(occlusion,gridPoint(grid,relative.xy),z);'
    vertex=vertex.replace('void main(){',prefix+'void main(){').replace('    normal=bodyAxes()*n;', '    normal=bodyAxes()*n;\n'+extra)
    pathlib.Path(path).write_text(vertex)
    sys.exit(0)

if stage:
    prefix='layout(location=6) in vec4 exteriorFlux;'
    gate='exteriorFlux.w'
    if name=='vcloud':
        gate+='*airLight(occlusion,gridPoint(grid,relative.xy),z)'
    if name=='stageprofile':
        prefix+='\nlayout(location=7) in vec2 terrainSignal;'
        gate+='*(terrainSignal.y>0.?solarCoverage(terrainSignal.x,terrainSignal.y):terrainSignal.x)'
    if name=='stagetight':
        prefix+='\nlayout(location=7) in float terrainGate;'
        gate+='*(terrainGate<.9999&&terrainGate>.0001?airLight(occlusion,gridPoint(grid,relative.xy),z):terrainGate)'
    replace('layout(early_fragment_tests) in;',prefix+'\nlayout(early_fragment_tests) in;')
    replace('vec3 dome=cloudAmbient(relative.xy,z);','vec3 dome=exteriorFlux.xyz;')
    replace('float beamGate=cloudLight(relative.xy,z)*airLight(occlusion,gridPoint(grid,relative.xy),z);','float beamGate='+gate+';')

if name == 'flat':
    shader = shader[:shader.index('void main()')] + '''
void main() {
    color=vec4(details.x,details.y,details.z,-1./gl_FragCoord.w);
}
'''
elif name == 'principal':
    replace('float major=max(ax,ay),minor=min(ax,ay);', '''
    float shear=2.*dot(dx,dy);
    float discriminant=length(vec2(ax-ay,shear));
    float major=.5*(ax+ay+discriminant),minor=.5*max(0.,ax+ay-discriminant);''')
    replace('vec2 shift=borderScale*(bearing*(ax>ay?dx:dy))*size*(.25*blend);', '''
        vec2 axis=ax>ay?vec2(discriminant+(ax-ay),shear):vec2(shear,discriminant+(ay-ax));
        vec2 delta=(axis.x*dx+axis.y*dy)*inversesqrt(max(dot(axis,axis),1.e-28));
        vec2 shift=borderScale*(bearing*delta)*size*(.25*blend);''')
elif name == 'mips':
    start = shader.index('    float ax=dot(dx,dx),ay=dot(dy,dy);')
    end = shader.index('    vec2 marks=',start)
    shader = shader[:start]+'''    float radiusTexels=large ? 116. : 58.;
    vec4 ink=textureLod(scales,uv,log2(max(1.,pixel*radiusTexels)));
''' + shader[end:]
elif name == 'dials':
    replace('base=facePaint(id,card,2.*dx,2.*dy,gap*.46,projectionOffset);','base=cardBlack;')
elif name == 'print':
    replace('if(texels<.84)', 'if(false)')
elif name == 'crystal':
    replace('crystal(id,surface,card,2.*dx,2.*dy,tangent,bitangent,base,rough,n);','')
elif name == 'cast':
    replace('float unblocked=aircraftSun(aircraftMap,relative,normalize(normal)*(gl_FrontFacing?1.:-1.));','float unblocked=1.;')
elif stage or name == 'legacy':
    pass
elif name == 'paint':
    replace('applyPaint(coat,rough,n,scale*localPos,localN);','')
elif name == 'lamps':
    replace('glow+=localLight(n,diffuse,id,skyFlux);','')
elif name == 'reflection':
    replace('vec3 probe=environment(reflected,rough);','vec3 probe=ambient.rgb;')
elif name == 'lighting':
    shader = shader[:shader.index('    float a=rough*rough;')] + '''
    color=vec4(glow+base*ao,-1./gl_FragCoord.w);
}
'''
else:
    raise ValueError(name)
pathlib.Path(path).write_text(shader)
