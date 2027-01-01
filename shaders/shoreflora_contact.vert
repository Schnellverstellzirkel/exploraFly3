#version 460
#extension GL_GOOGLE_include_directive : require
#include "shoreflora.glsl"
#include "shoreflora_substrate.glsl"
const float pi=3.14159265359;
#include "terrain_light.glsl"
layout(location=0) flat out vec4 centre;
layout(location=1) flat out vec4 axisU;
layout(location=2) flat out vec4 axisV;
layout(location=3) flat out vec4 axisN;
layout(location=4) flat out vec4 beam;
layout(location=5) flat out vec4 correction;
layout(location=6) flat out vec2 detail;

void main() {
    uint index=uint(gl_InstanceIndex);
    bool plant=index>=count;
    Clast rock=clasts[plant?bushAddress(index-count):index];
    uint variant=rock.data.z&127u;
    bool tall=(variant&8u)!=0u;
    float crown=tall?.34:.24;
    vec4 lower=plant?vec4(-.61,-.61,0.,.32):bounds[variant*2u];
    vec4 upper=plant?vec4(.61,.61,2.*crown+.07,crown):bounds[variant*2u+1u];
    mat3 ground=support(rock.data);
    mat3 axes=plant?growth(ground,rock.data):ground;
    float width=max(.00001,rock.root.w);
    centre=vec4(rock.root.xyz,1./width);
    axisU=vec4(axes[0],plant?-float(((rock.data.z>>4u)&2047u)+1u):float(variant*14u));
    axisV=vec4(axes[1],upper.w);
    axisN=vec4(axes[2],lower.w);
    vec4 cover=unpackUnorm4x8(rock.data.w);
    beam=vec4(sun.xyz*axes,cover.y);
    bool bank=!plant && (rock.data.z&128u)!=0u;
    bool sea=bank && grid.eye.z+rock.root.z<6.;
    // Only foliage addresses the crown array. A negative index marks
    // bank pieces, including chips with the same mesh as a dry clast.
    detail=vec2(sea?-1.:cover.w,bank?-1.:float(shrubVariant(rock.data)*6u));
    // The light fraction of sunlight varies by channel. Blend out the
    // largest fraction and restore the difference in reflected skylight.
    // Atmospheric colour from the canopy-free sky, magnitude from the
    // cloud and terrain shadow footprint sampled in the placement pass.
    float terrainSun=dot(sun.xyz,ground[2]);
    vec3 sunlight=direct.rgb*(max(0.,terrainSun)*unpackSnorm4x8(rock.data.y).w*.318309886);
    float access=unpackSnorm4x8(rock.data.x).w;
    vec3 sky=ambient.rgb*(vec3(.155,.14,.12)+vec3(.66,.83,1.08)*access);
    float scale=sunlight.g*(1.-cover.y)/max(.0001,sky.g*cover.y);
    vec3 albedo=vec3(.053,.081,.027);
    if(!plant) {
        // The chromatic part of the unshadowed return belongs to the
        // receiver. Match its terrain slope and projected ground cover.
        float green=bank?0.:substrateGreen(cover.w,ground[2].z);
        albedo=stoneSubstrate(cover,bank,green);
        sky=slopeFlux(ground[2],ground[2],access,ambient.rgb,1.,1.,green,0.);
        if(weather.w<=0.||cover.y==0.)scale=1.;
    }
    vec3 energy=sunlight+sky*scale;
    vec3 weight=sunlight/max(energy,vec3(.0001));
    float highLight=max(weight.x,max(weight.y,weight.z));
    if(!plant)beam.w=weight.g;
    correction=vec4(albedo*max(vec3(0.),highLight*energy-sunlight),highLight);
    // Project the whole hull box. Clip long shadows to local contact
    // support, since the terrain can bend out of the tangent quad.
    vec2 shift=(sun.xyz*ground).xy*(upper.z/max(.08,terrainSun));
    shift*=min(1.,1.16/max(.01,length(shift)))*smoothstep(0.,.04,beam.w);
    vec2 reach=vec2(1.45*lower.w);
    vec2 minimum=min(-reach,lower.xy-.095-max(shift,vec2(0.)));
    vec2 maximum=max(reach,upper.xy+.095-min(shift,vec2(0.)));
    bool high=gl_VertexIndex==1 || gl_VertexIndex==2 || gl_VertexIndex==4;
    bool right=gl_VertexIndex==2 || gl_VertexIndex==4 || gl_VertexIndex==5;
    vec2 uv=mix(minimum,maximum,bvec2(high,right));
    gl_Position=project(lens,rock.root.xyz+width*(ground[0]*uv.x+ground[1]*uv.y));
}
