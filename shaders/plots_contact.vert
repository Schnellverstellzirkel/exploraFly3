#version 460
#extension GL_GOOGLE_include_directive : require
#define PLOTS_VERTEX
#include "plots_frame.glsl"
layout(location=0) flat out vec4 centre;
layout(location=1) flat out vec4 dimensions;
layout(location=2) flat out vec4 projected;
layout(location=3) flat out float run;
void main(){
    Farm f=item[gl_InstanceIndex];
    uint shape=uint(f.origin.w)&3u;
    centre=vec4(f.origin.xyz,float(shape));
    float scale=shape==BALE?.89:shape==GATE?.21:.27;
    float mpp=pixel.z*max(0.,dot(lens.forward.xyz,centre.xyz));
    if(mpp>=scale) {
        gl_Position=vec4(0.,0.,0.,-1.);
        return;
    }
    // Orient the receiver hull along the solar projection, or along
    // the actual leaf when multiple rails share the same shadow volume.
    vec2 shift=-sun.xy/max(.025,sun.z);
    float s=length(shift);
    vec2 axis=(shape==GATE||shape==BRACE)?f.axis.xy:s>.0001?shift/s:vec2(1.,0.);
    mat2 axes=farmAxes(axis);
    shift=transpose(axes)*shift;
    float height=f.axis.w;
    float padding=shape==BALE?.54:.17;
    vec2 margin=shape==GATE?vec2(.5*f.axis.z+.14,.14):vec2(f.axis.z+padding);
    if(shape==GATE)centre.xy+=axis*(.5*f.axis.z);
    float reach=min(8.,s*(height+.7)/max(.18,1.-s*.33));
    vec2 move=.5*shift*(reach/max(s,.0001));
    run=shape==BRACE?length(f.link.xy):0.;
    float pad=(shape==GATE?.84:.46)+.34*reach;
    vec2 extent=margin+abs(move)+min(mpp,.5);
    if(shape==BRACE){
        move.x+=.5*run;
        extent.x+=.5*run;
        pad+=.34*run;
    }
    vec2 corner=vec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1)*2.-1.;
    vec2 local=move+corner*extent;
    vec3 p=centre.xyz+vec3(axes*local,(gl_VertexIndex&4)==0?-pad:pad);
    p.z-=dropAt(p.xy);
    dimensions=vec4(axis,f.axis.z,height);
    projected=vec4(shift,pad,1.-smoothstep(.63*scale,scale,mpp));
    gl_Position=project(lens,p);
}
