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
// The clear sheet and the abraded area beside the bond feed a narrow
// and a broad cone. Add the visible moments to sample the sky once.
vec3 borderFill(vec3 boundary) {
    vec3 clear=normalize(boundary-pilot());
    vec3 incident=normalize(local-pilot());
    vec3 sampleDir=cabinAxes()*normalize(mix(incident,clear,2.38));
    vec2 core=clippedCone(sampleDir.z,.042,.105);
    vec2 halo=clippedCone(sampleDir.z,.042,.365);
    vec2 mass=vec2(.77*core.x,.23*halo.x);
    float visible=mass.x+mass.y;
    float height=dot(mass,vec2(core.y,halo.y))/max(.0001,visible);
    vec3 source=skyLight(normalize(sampleDir+vec3(0.,0.,height)));
    float flux=dot(source,vec3(.2126,.7152,.0722));
    // Effective extinction from the clear edge to each seat ring.
    float path=length(local-boundary);
    vec3 transfer=vec3(.164,.190,.256)*exp2(-vec3(80.,39.,46.)*path);
    float warmth=smoothstep(.845,.948,dot(sampleDir,sunlight.xyz));
    transfer*=vec3(.785,.996,1.122)+warmth*vec3(.37,-.074,-.218);
    // Less of the opening is available low on the posts. The upper
    // bead screens the directional return as the sun dips behind it.
    float opening=.12+.88*smoothstep(-.17,.09,boundary.z);
    float vertical=dot(sunlight.xyz-sampleDir,cabinAxes()[2]);
    float upper=clippedCone(vertical,.060,.094).x;
    // The scattered component has a longer path to the opposite bead.
    float spill=.316*exp2(-98.*path)+.746*upper*smoothstep(.04,.72,dot(sampleDir,sunlight.xyz));
    return transfer*mix(source,vec3(flux),.815)*(visible*opening*spill);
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
    if(part==Reveal)fill.y=v.coordinates.w;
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
