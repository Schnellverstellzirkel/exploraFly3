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
    if(part==Gasket)fill=borderFill(vec3(v.normal.w,v.coordinates.zw));
    if(part==CompassFace)tex=vec2(sin(tex.x*6.2831853),cos(tex.x*6.2831853))*tex.y;
    if(part>=Powder && v.normal.w>0.){
        mat3 body=airframe();
        vec3 shaft=normalize(-body[1]+.115*body[2]);
        if(v.normal.w==1.){
            vec3 d=local-v.coordinates.xyz;
            float a=-aim.x*1.28,c=cos(a),s=sin(a);
            // Rotate in the tilted instrument plane, then slide the shaft.
            local=v.coordinates.xyz+d*c+cross(shaft,d)*s+
                  shaft*(dot(shaft,d)*(1.-c)+.074*aim.y);
            normal=normal*c+cross(shaft,normal)*s+shaft*dot(shaft,normal)*(1.-c);
        }else{
            local-=shaft*(.064*aim.z);
        }
    }
    gl_Position=project(lens,cabinAxes()*(local-pilot()));
    scan=.5*(gl_Position.xy/gl_Position.w+lens.offset.xy);
}
