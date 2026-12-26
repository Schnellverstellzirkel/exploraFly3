#version 460
#extension GL_GOOGLE_include_directive : require
#include "shoreflora.glsl"
layout(location=0) out vec3 point;
layout(location=1) out vec4 local;
layout(location=2) out vec3 radial;
layout(location=3) flat out vec4 light;
layout(location=4) flat out vec4 phase;
layout(location=5) flat out vec4 ground;
layout(location=6) flat out vec3 substrate;

void main() {
    Clast rock=clasts[gl_InstanceIndex];
    uint id=rock.data.z;
    uvec4 vertex=shape[(id&63u)*24u+uint(gl_VertexIndex)];
    vec3 q=vec3(unpackSnorm2x16(vertex.x),unpackSnorm2x16(vertex.y).x);
    mat3 axes=support(rock.data);
    local=vec4((axes*q)*rock.root.w,q.z);
    point=rock.root.xyz+local.xyz;
    radial=axes*unpackSnorm4x8(vertex.z).xyz;
    vec4 s=unpackUnorm4x8(rock.data.w);
    light=vec4(unpackSnorm4x8(rock.data.x).w,unpackSnorm4x8(rock.data.y).w,2.*s.x,s.z);
    phase=vec4(unpackUnorm4x8(id).yzw,unpackSnorm4x8(vertex.z).w);
    ground=vec4(axes[2],1./bounds[(id&63u)*2u].w);
    substrate=mix(vec3(.142,.133,.113)*light.z,vec3(.053,.081,.027),smoothstep(.2,.8,s.w));
    gl_ClipDistance[0]=point.z+grid.eye.z;
    gl_Position=project(lens,point);
}
