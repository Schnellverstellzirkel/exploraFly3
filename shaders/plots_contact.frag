#version 460
#extension GL_GOOGLE_include_directive : require
#include "plots_frame.glsl"
#include "plots_light.glsl"
layout(binding=2) uniform sampler2D groundZ;
layout(location=0) flat in vec4 centre;
layout(location=1) flat in vec4 dimensions;
layout(location=2) flat in vec4 projected;
layout(location=3) flat in float run;
layout(location=0) out vec4 color;

float bar(vec2 p,vec2 a,vec2 b,float radiusM,float blur){
    vec2 axis=b-a;
    vec2 d=p-a-axis*sat(dot(p-a,axis)/max(1.e-10,dot(axis,axis)));
    float distance=length(d);
    // Difference of edge integrals keeps a thin rail's energy proportional
    // to its projected width even when both edges hit the same pixel.
    return sat(.5+(radiusM-distance)/blur)-sat(.5+(-radiusM-distance)/blur);
}

float gateShadow(vec3 p,float halfLength,vec2 slope,float blur) {
    vec2 projectedPoint=p.xy+p.z*slope;
    vec2 closest=vec2(halfLength,0.);
    float spread=.0215*sqrt(1.+slope.y*slope.y);
    float shade=0.;
    const float levels[5]=float[5](0.,.20,.43,.72,1.10);
    for(int i=0;i<5;++i){
        vec2 shift=levels[i]*slope;
        float z=levels[i]-p.z;
        if(z>0.)shade=max(shade,bar(projectedPoint,shift-closest,shift+closest,spread,blur+.0093*z));
    }
    for(int i=-1;i<=1;++i){
        vec2 a=float(i)*closest;
        shade=max(shade,bar(projectedPoint,a,a+1.10*slope,.0215,blur+.006));
    }
    return max(shade,bar(projectedPoint,-closest,closest+slope*1.1,.0165,blur+.006));
}

void main(){
    vec2 uv=gl_FragCoord.xy*pixel.xy;
    vec2 ndc=2.*uv-1.+lens.offset.xy;
    vec3 ray=lens.forward.xyz+lens.right.xyz*(ndc.x*lens.right.w)
                               -lens.up.xyz*(ndc.y*lens.up.w);
    float depth=texelFetch(groundZ,ivec2(gl_FragCoord.xy),0).r;
    float axial=lens.forward.w/max(1.e-8,depth);
    vec3 relative=ray*axial;
    vec3 normal=cross(dFdy(relative),dFdx(relative));
    vec3 p=relative-centre.xyz;
    p.z+=dropAt(relative.xy);
    p.xy=transpose(farmAxes(dimensions.xy))*p.xy;
    float height=dimensions.w;
    if(depth==0.||p.z< -projected.z||p.z>=min(height,projected.z))discard;
    vec2 slope=projected.xy;
    float mpp=clamp(pixel.z*axial,.0001,.9);
    normal*=inversesqrt(max(1.e-18,dot(normal,normal)));
    float blur=mpp*inversesqrt(max(.18,abs(dot(normal,normalize(ray)))));
    float radiusM=dimensions.z;
    float shade=0.,ambientLoss=0.,reach;
    if(centre.w==float(GATE)){
        reach=max(0.,length(p.xy)-.5*radiusM);
        if(sun.z>.025)shade=gateShadow(p,.5*radiusM,slope,blur);
    }else if(centre.w==float(BRACE)){
        reach=length(p.xy-vec2(clamp(p.x,0.,run),0.));
        vec2 end=vec2(run,0.)+height*slope;
        vec2 normal2=vec2(-end.y,end.x)*inversesqrt(max(1.e-8,dot(end,end)));
        float width=radiusM*sqrt(1.+sq(dot(normal2,slope)));
        shade=bar(p.xy+p.z*slope,vec2(0.),end,width,blur+.006*max(.1,height-p.z));
    }else{
        float lengthX=max(0.,(height-p.z)*slope.x);
        reach=clamp(p.x,0.,lengthX);
        float distance=length(p.xy);
        float gap=max(0.,distance-radiusM);
        float limit=centre.w==float(BALE)?.52:.14;
        ambientLoss=.53*(1.-smoothstep(.0,limit,gap))*
                    radiusM*inversesqrt(radiusM*radiusM+gap*gap);
        float solarBlur=.0093*length(vec2(reach,max(.0,height-p.z)));
        shade=bar(p.xy,vec2(0.),vec2(lengthX,0.),radiusM,blur+solarBlur);
    }
    shade*=smoothstep(.025,.11,sun.z)*(1.-smoothstep(6.,8.,reach));
    if(shade+ambientLoss<.004)discard;
    float h=grid.eye.z+relative.z+dropAt(relative.xy);
    vec3 lit=direct.rgb*(max(dot(normal,sun.xyz),0.)*invPi*
             groundLight(occlusion,gridPoint(grid,relative.xy))*cloudLight(relative.xy,h));
    const vec3 luma=vec3(.2126,.7152,.0722);
    float ratio=dot(lit,luma)/max(1.e-7,dot(lit+cloudAmbient(relative.xy,h),luma));
    float opacity=projected.w*mix(ambientLoss,shade,ratio);
    // Remove only the intercepted receiver lighting. Preserve inscattering
    // and axial depth through the blend operation.
    vec3 air=aerial(relative,vec3(0.),1./axial,gl_FragCoord.xy).rgb;
    color=vec4(air,opacity);
}
