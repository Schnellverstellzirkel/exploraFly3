#version 460
#extension GL_GOOGLE_include_directive : require
#define PLOTS_VERTEX
#include "plots_frame.glsl"

layout(location=0) flat out vec4 equation;
layout(location=1) flat out vec4 crossSection;
layout(location=2) flat out vec4 dye;
layout(location=3) out vec3 relative;
layout(location=4) flat out vec2 incidence;

// Three chord intervals approximate the taut line's parabolic sag.
// Both end points use the actual insulator centres measured in metres.
vec3 attachment(Farm f,float z,float t){
    vec2 v=vec2(-f.axis.y,f.axis.x);
    float height=z-4.*f.link.w*t*(1.-t);
    return f.origin.xyz+vec3(v*(f.axis.z+.038),height)+t*f.link.xyz;
}
void main() {
    Farm f=item[gl_InstanceIndex];
    uint id=uint(f.origin.w);
    uint k=uint(gl_VertexIndex)>>2u;
    vec3 a,b;
    float radiusM=.00125;
    vec3 metal=vec3(.143,.153,.158);
    dye=vec4(metal,.23);
    if((id&3u)==GATE) {
        vec3 u=vec3(f.axis.xy,0.);
        vec3 run=u*f.axis.z;
        radiusM=.0215;
        if(k<5u){
            const float offsets[5]=float[5](0.,.20,.43,.72,1.1);
            a=f.origin.xyz+vec3(0.,0.,offsets[k]);
            b=a+run;
        }else if(k<8u){
            a=f.origin.xyz+run*(.5*float(k-5u));
            b=a+vec3(0.,0.,1.1);
        }else{
            a=f.origin.xyz;
            b=a+run+vec3(0.,0.,1.1);
            radiusM=.0165;
        }
        dye=vec4(.168,.181,.187,.51);
    }else if((id&3u)==BRACE){
        a=f.origin.xyz;
        b=a+f.link.xyz;
        radiusM=f.axis.z;
        dye=vec4(stakeDye(id),.39);
    }else if(pixel.w<4.&&k==0u){
        a=f.origin.xyz;
        b=a+vec3(0.,0.,f.axis.w);
        radiusM=f.axis.z;
        dye=vec4(stakeDye(id),.39);
    }else{
        if(f.link.w==0.){
            gl_Position=vec4(0.,0.,0.,-1.);
            return;
        }
        if(pixel.w<4.){
            float z=k==1u?.6:1.;
            a=attachment(f,z,0.);
            b=attachment(f,z,1.);
        }else{
            float z=k<3u?.6:1.;
            float t=float(k%3u);
            a=attachment(f,z,t/3.);
            b=attachment(f,z,(t+1.)/3.);
        }
    }
    a.z-=dropAt(a.xy);
    b.z-=dropAt(b.xy);
    float da=dot(lens.forward.xyz,a), db=dot(lens.forward.xyz,b);
    float nearZ=lens.forward.w;
    if(max(da,db)<=nearZ){
        gl_Position=vec4(0.,0.,0.,-1.);
        return;
    }
    if(da<nearZ)a=mix(a,b,(nearZ-da)/(db-da));
    if(db<nearZ)b=mix(b,a,(nearZ-db)/(da-db));
    vec4 ca=project(lens,a), cb=project(lens,b);
    vec2 start=(.5+.5*ca.xy/ca.w)/pixel.xy;
    vec2 dp=(cb.xy/cb.w-ca.xy/ca.w)*(.5/pixel.xy);
    float len=length(dp);
    if(len<.002){
        gl_Position=vec4(0.,0.,0.,-1.);
        return;
    }
    vec2 t=dp/len, n=vec2(-t.y,t.x);
    equation=vec4(start,t);
    // The projected radius grows off-axis. The depth derivative of
    // perspective division contributes the forward component.
    vec2 projectedA=(ca.xy/ca.w+lens.offset.xy)*vec2(lens.right.w,lens.up.w);
    float width=radiusM*sqrt(1.+sq(dot(n,projectedA)))/pixel.z;
    vec2 radii=width/vec2(ca.w,cb.w);
    crossSection=vec4(len,radii,max(abs(t.x),abs(t.y)));
    bool end=(gl_VertexIndex&1)!=0;
    relative=end?b:a;
    vec4 clip=end?cb:ca;
    float side=(gl_VertexIndex&2)==0?-1.:1.;
    vec2 pad=(end?.78:-.78)*t+side*(.78+(end?radii.y:radii.x))*n;
    clip.xy+=pad*(2.*pixel.xy)*clip.w;
    gl_Position=clip;

    // Projected-width average of Lambertian normals over the visible
    // cylinder. The same integral applies to the thin post fallback.
    vec3 d=normalize(b-a);
    vec3 w=d*dot(a,d)-a;
    w*=inversesqrt(max(1.e-10,dot(w,w)));
    vec3 l=sun.xyz-d*dot(d,sun.xyz);
    float m=length(l);
    float c=clamp(dot(w,l)/max(.00001,m),-1.,1.);
    incidence=vec2(.25*m*(sqrt(max(0.,1.-c*c))+acos(-c)*c),
                   .5+.39269908*w.z);
}
