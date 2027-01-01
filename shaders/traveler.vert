#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "traveler.inc"
#include "traveler_instruments.glsl"
#include "airfield_light.glsl"
struct Vertex { vec4 point,normal,coordinates; };
layout(binding=1,std430) readonly buffer Mesh { Vertex mesh[]; };
layout(location=0) out vec3 local;
layout(location=1) out vec3 normal;
layout(location=2) out vec2 tex;
layout(location=3) flat out int part;
layout(location=4) noperspective out vec2 scan;
layout(location=5) out vec3 fill;
// Directional fill from the clear region beside a bonded edge. Integrate
// the clipped lobe before sampling the sky at its visible centroid.
vec3 borderFill(vec3 boundary) {
    vec3 clear=normalize(boundary-pilot());
    vec3 incident=normalize(local-pilot());
    vec3 sampleDir=cabinAxes()*normalize(mix(incident,clear,2.38));
    vec2 lobe=clippedCone(sampleDir.z,.038,.117);
    vec3 source=skyLight(normalize(sampleDir+vec3(0.,0.,lobe.y)));
    float flux=dot(source,vec3(.2126,.7152,.0722));
    float path=length(local-boundary);
    return vec3(.110,.166,.227)*mix(source,vec3(flux),.782)*lobe.x*exp2(-72.94*path);
}

void main(){
    Vertex v=mesh[gl_VertexIndex];
    local=v.point.xyz;
    normal=v.normal.xyz;
    tex=v.coordinates.xy;
    fill=vec3(v.coordinates.z,0.,0.);
    part=int(v.point.w);
    // The thin slide on the mat has the latch lever's black finish.
    // Keep distinct mesh tags for the open strip and the closed handle.
    if(part==DeckSlide)part=Lever;
    if(part==FrameLiner){
        fill.y=v.coordinates.w;
        // Broad sources change slowly over the fitted shell. The
        // opposite window and the coaming lie below the bow.
        float side=max(0.,dot(normal,normalize(vec3(.69,.176,-.04)-local)));
        float deck=max(0.,dot(normal,normalize(vec3(.205,1.30,-.322)-local)));
        fill.z=.03*side+.10*deck;
    }
    if(part==Gasket)fill=borderFill(vec3(v.normal.w,v.coordinates.zw));
    if(part==CompassFace)tex=vec2(sin(tex.x*6.2831853),cos(tex.x*6.2831853))*tex.y;
    if(part>=Powder && v.normal.w>0.){
        mat3 body=airframe();
        vec3 shaft=normalize(-body[1]+.115*body[2]);
        if(v.normal.w==2.){
            local-=shaft*(.064*aim.z);
        }else{
            vec3 d=local-v.coordinates.xyz;
            float a=-aim.x*1.28;
            float stroke=.074*aim.y;
            if(part==WingSkin){
                float side=sign(tex.x),command=side*aim.x;
                d=body*vec3(0.,v.coordinates.zw);
                shaft=normalize(body[0]+body[2]*(side*.08748866));
                a=v.normal.w==3.?radians(30.)*aim.w:
                   radians(command>0.?-15.:-7.5)*command;
                stroke=0.;
            }
            float c=cos(a),s=sin(a);
            // Rotate about the hinge axis. Only the yokes slide.
            local+=(c-1.)*d+cross(shaft,d)*s+shaft*(dot(shaft,d)*(1.-c)+stroke);
            normal=normal*c+cross(shaft,normal)*s+shaft*dot(shaft,normal)*(1.-c);
        }
    }
    gl_Position=project(lens,cabinAxes()*(local-pilot()));
    scan=.5*(gl_Position.xy/gl_Position.w+lens.offset.xy);
}
