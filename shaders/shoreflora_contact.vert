#version 460
#extension GL_GOOGLE_include_directive : require
#include "shoreflora.glsl"
layout(location=0) flat out vec4 centre;
layout(location=1) flat out vec4 axisU;
layout(location=2) flat out vec4 axisV;
layout(location=3) flat out vec4 axisN;
layout(location=4) flat out vec4 beam;
layout(location=5) flat out vec4 correction;

void main() {
    Clast rock=clasts[gl_InstanceIndex];
    uint variant=rock.data.z&63u;
    vec4 lower=bounds[variant*2u],upper=bounds[variant*2u+1u];
    mat3 axes=support(rock.data);
    float width=max(.00001,rock.root.w);
    centre=vec4(rock.root.xyz,1./width);
    axisU=vec4(axes[0],float(variant*14u));
    axisV=vec4(axes[1],upper.w);
    axisN=vec4(axes[2],lower.w);
    vec4 cover=unpackUnorm4x8(rock.data.w);
    beam=vec4(sun.xyz*axes,cover.y);
    // The light fraction of sunlight varies by channel. Blend out the
    // largest fraction and restore the difference in reflected skylight.
    // Atmospheric colour from the canopy-free sky, magnitude from the
    // cloud and terrain shadow footprint sampled in the placement pass.
    vec3 sunlight=direct.rgb*(max(0.,beam.z)*unpackSnorm4x8(rock.data.y).w*.318309886);
    vec3 sky=ambient.rgb*(vec3(.155,.14,.12)+vec3(.66,.83,1.08)*unpackSnorm4x8(rock.data.x).w);
    vec3 energy=sunlight+sky*(sunlight.g*(1.-cover.y)/max(.0001,sky.g*cover.y));
    vec3 weight=sunlight/max(energy,vec3(.0001));
    float highLight=max(weight.x,max(weight.y,weight.z));
    vec3 albedo=vec3(.142,.133,.113)*hostReflectance(cover);
    correction=vec4(albedo*max(vec3(0.),highLight*energy-sunlight),highLight);
    // Project the whole hull box. Clip long shadows to local contact
    // support, since the terrain can bend out of the tangent quad.
    vec2 shift=beam.xy*(upper.z/max(.08,beam.z));
    shift*=min(1.,1.16/max(.01,length(shift)))*smoothstep(0.,.04,beam.w);
    vec2 reach=vec2(1.45*lower.w);
    vec2 minimum=min(-reach,lower.xy-.095-max(shift,vec2(0.)));
    vec2 maximum=max(reach,upper.xy+.095-min(shift,vec2(0.)));
    bool high=gl_VertexIndex==1 || gl_VertexIndex==2 || gl_VertexIndex==4;
    bool right=gl_VertexIndex==2 || gl_VertexIndex==4 || gl_VertexIndex==5;
    vec2 uv=mix(minimum,maximum,bvec2(high,right));
    gl_Position=project(lens,rock.root.xyz+width*(axes[0]*uv.x+axes[1]*uv.y));
}
