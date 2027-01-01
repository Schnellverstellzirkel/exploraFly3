#version 460
#extension GL_GOOGLE_include_directive : require
#include "shoreflora.glsl"
const float pi=3.14159265359;
#include "terrain_light.glsl"
#include "mist.glsl"
#include "stone.glsl"
#include "geology_specular.glsl"
#define CLOUD_LIGHT_BINDING 5
#include "cloudlight.glsl"
layout(binding=3) uniform sampler3D scatter;
layout(binding=4) uniform sampler3D through;
#include "shoreflora_air.glsl"
layout(location=0) in vec3 point;
layout(location=1) in vec4 local;
layout(location=2) in vec3 radial;
layout(location=3) flat in vec4 light;
layout(location=4) flat in vec4 phase;
layout(location=5) flat in vec4 ground;
layout(location=6) flat in vec3 substrate;
layout(location=7) flat in vec3 shore;
layout(location=8) flat in vec4 tangent;
layout(location=9) flat in uint neighbours;
layout(binding=9) uniform sampler2D crests;
layout(binding=10) uniform sampler2D strata;
layout(location=0) out vec4 result;

// Ground radiosity reaching this facet. A light-facing point cannot see
// its shadow on the support plane of a convex hull. On the other faces,
// intersect the visible ground hemisphere with a bounded shadow wedge.
// See research/shoreflora/bounce.cpp for the closed polygonal reference.
vec3 incident(vec3 face) {
    float z=max(.0001,local.w*ground.w);
    float mu=clamp(dot(face,ground.xyz),-1.,1.);
    float g=.5-.5*mu;
    float lightCos=max(0.,dot(ground.xyz,sun.xyz));
    float reach=max(0.,-dot(face,sun.xyz))*(.40+.25*mu+z);
    float a=z*(lightCos+.36)+mu*reach;
    float cosine=a*inversesqrt(max(1.e-10,a*a+reach*reach*(1.-mu*mu)));
    float lit=clamp(.5*(cosine-mu),0.,g);
    float open=g*clamp(.325+.30*mu+.675*z/(z+.08),0.,1.);
    // Only the intersection of the sky and the upper support
    // hemisphere reaches this face. A tilted terrain horizon can
    // expose rock above, or hide sky below, the local tangent.
    float clarity,cloud;
    vec3 sky=cloudAmbient(point.xy,grid.eye.z+point.z,clarity,cloud);
    float access=clamp(2.*light.x/max(.01,1.+ground.z),0.,1.);
    float opening=min(1.-g,.5+.5*face.z)*access;
    vec3 dome=meanSky(face,sky,clarity)*opening;
    vec3 hills=sky*access+direct.rgb*(max(sun.z,0.)*cloud*.318309886);
    vec3 reflected=sky*(light.x*open)+direct.rgb*(light.y*lightCos*lit*.318309886);
    return dome+substrate*(reflected+hills*(1.-g-opening));
}

// A single mip based on the long side of a grazing pixel erases
// detail across the facet. Find the principal direction of the screen
// Jacobian once in clast space. Both material charts share that line.
vec3 filterSpan(vec3 dx,vec3 dy,float area,float pixel,inout float width) {
    float detail=1.-smoothstep(.007,.027,pixel*tangent.w);
    if(detail<=0. || width*width<=1.05*area)return vec3(0.);
    float a=dot(dx,dx),b=dot(dx,dy),c=dot(dy,dy);
    float gap=length(vec2(a-c,2.*b));
    float major=sqrt(.5*(a+c+gap));
    float minor=area/max(1.e-12,major);
    vec2 v=a>c?vec2(gap+(a-c),2.*b):vec2(2.*b,gap+(c-a));
    v*=inversesqrt(max(1.e-24,dot(v,v)));
    // Two symmetric taps. Limit the aspect ratio to keep the trilinear
    // reconstruction kernels overlapping at the narrowest mip.
    float amount=detail*smoothstep(1.3,1.9,major/max(1.e-12,minor));
    width=mix(width,max(minor,major/3.),amount);
    return (dx*v.x+dy*v.y)*(.25*amount);
}

// Integrate encoded slopes, reflectance and relief together before
// normalising or applying the nonlinear crust/reflectance response.
Rock projectedRock(sampler2D source,vec3 q,vec3 n,vec3 span,float lod,
                   float phaseY,vec2 neutral) {
    vec3 a=n*n;
    a*=a;
    a/=dot(a,vec3(1.));
    vec3 h=q+span;
    vec2 shift=vec2(phaseY,0.);
    vec4 x=textureLod(source,h.yz,lod);
    vec4 y=textureLod(source,h.xz+shift,lod);
    vec4 z=textureLod(source,h.xy,lod);
    if(dot(span,span)>0.) {
        h=q-span;
        x=.5*(x+textureLod(source,h.yz,lod));
        y=.5*(y+textureLod(source,h.xz+shift,lod));
        z=.5*(z+textureLod(source,h.xy,lod));
    }
    vec3 slope=vec3(0.,x.rg-neutral)*a.x+vec3(y.r-neutral.x,0.,y.g-neutral.y)*a.y
              +vec3(z.rg-neutral,0.)*a.z;
    vec2 sampleBA=x.ba*a.x+y.ba*a.y+z.ba*a.z;
    float ratio=sampleBA.x*(255./128.);
    return Rock(2.*slope,ratio*ratio,sampleBA.y);
}

// Secondary fractures share the two steep regional joint directions.
// Nearest 1/64 horizontal coefficients make the 6 m material wrap
// exactly on the same 384 m chart as the triplanar bedrock. Oblique
// gradients map by the transpose of the world-to-texture transform.
Rock bedding(vec3 surface,vec3 n,float width,vec3 span) {
    const vec3 u=vec3(9./64.,63./64.,.052407779);
    const vec3 v=vec3(-60./64.,-23./64.,.140540835);
    const vec3 w=normalize(cross(u,v));
    const mat3 frame=mat3(u,v,vec3(12./64.,-5./64.,w.z));
    const mat3 normals=mat3(normalize(cross(v,frame[2])),normalize(cross(frame[2],u)),w);
    vec3 q=(surface*frame)/6.;
    float lod=log2(max(.01,1024.*width/6.))+.16;
    Rock value=projectedRock(strata,q,n*normals,(span*frame)/6.,lod,.73,vec2(.5));
    value.slope=frame*value.slope;
    return value;
}

// The wear band starts where a sphere rolled around the ridge would
// leave an intact face. On the adjacent support plane the distance is
// R * (1 - cos(theta)). Evaluate only on resolved blocks.
vec3 wornFace(vec3 geo,float pixel) {
    float wear=phase.w;
    vec3 smoothN=normalize(mix(geo,radial,.14+.72*wear));
    float size=pixel*tangent.w;
    float resolve=1.-smoothstep(.0035,.012,size);
    // Variants 64 and up form attached ribs and sheets. Preserve their
    // broad worn normals across the chart. Mobile chips and loose blocks
    // instead acquire a separate wear band around each exposed edge.
    if(shore.z>=64.*14. || resolve<=0.)return smoothN;

    vec3 q=local.xyz*tangent.w;
    float radius=.018+.144*wear*wear;
    vec3 rounded=geo;
    for(uint i=0u;i<(neighbours>>24u);++i) {
        uint id=(neighbours>>(4u*i))&15u;
        vec4 side=planes[uint(shore.z)+id];
        float offset=side.w-dot(q,side.xyz);
        float support=radius*max(.01,1.-dot(geo,side.xyz));
        float w=1.-smoothstep(0.,support,offset);
        rounded+=w*side.xyz;
    }
    return normalize(mix(smoothN,normalize(rounded+.035*radial),resolve));
}

void main() {
    float d=length(point);
    float pixel=d*2.*lens.up.w*limits.w;
    vec3 dx=dFdx(local.xyz),dy=dFdy(local.xyz);
    vec3 face=cross(dy,dx);
    float area=length(face);
    vec3 geo=face/max(1.e-14,area);
    mat3 axes=mat3(tangent.xyz,cross(ground.xyz,tangent.xyz),ground.xyz);
    vec3 localN=wornFace(geo,pixel);
    vec3 base=axes*localN;
    // Crest depth is distinct from the dry terrain attachment. Use
    // the same reverse-Z test as water so passing waves hide the foot.
    if(shore.y>=0. && grid.eye.z<128. && grid.eye.z+point.z<3. &&
       textureLod(crests,gl_FragCoord.xy*limits.zw,0.).x>gl_FragCoord.z)discard;
    // Bound the major footprint using both singular values a,b.
    // sqrt(a²+b²-ab) is exact face on or edge on, within 14% between.
    float footprint=sqrt(dot(dx,dx)+dot(dy,dy)-area);
    bool bank=shore.y>=0.;
    vec3 surface=local.xyz+phase.xyz*4.8;
    if(bank) {
        // Periodic world coordinates preserve material across adjacent
        // slabs and through LOD. 384 m contains both texture periods.
        vec2 anchor=(vec2(eye.index%196608)+.5)*(1./512.)-eye.residual;
        surface=vec3(anchor+point.xy,grid.eye.z+point.z+dropAt(point.xy));
    }
    // Loose clasts carry the cleavage with them. Shorten spacing
    // through the foliation while preserving the original dip on banks.
    const vec3 fabric=vec3(1.,1.,1.85);
    Rock mineral;
    float width=footprint;
    vec3 span=vec3(0.);
    if(bank) {
        mineral=sampleRock(surface,base,4.8,footprint,false);
    } else {
        span=filterSpan(dx,dy,area,pixel,width);
        mineral=bedding(surface*(1.9*fabric),localN/fabric,width*1.9,span*(1.9*fabric));
        mineral.slope=axes*(fabric*mineral.slope);
        mineral.ratio=mix(1.,mineral.ratio,.57);
    }
    vec3 grad=mineral.slope*(bank?.91:.58);
    float rind=.45*(mineral.relief-.5)+.12*(mineral.ratio-1.);
    float fine=1.-smoothstep(.004,bank?.095:.032,width);
    if(fine>0.) {
        Rock grain;
        if(bank) {
            grain=sampleRock(surface,base,.64,footprint,false);
        } else {
            float lod=log2(max(.01,1024.*width/.68))-.12;
            grain=projectedRock(stone,(surface+phase.zxy)/.68,localN,
                                span/.68,lod,0.,vec2(130.,127.)/255.);
            grain.slope=axes*grain.slope;
            rind+=fine*(.45*(grain.relief-.57)+.22*(grain.ratio-1.));
        }
        float amount=fine*(bank?.81:.89);
        grad+=grain.slope*amount;
        mineral.ratio*=mix(1.,grain.ratio,amount);
        mineral.relief+=amount*(grain.relief-.57)*.5;
    }
    if(bank && footprint<.34) {
        Rock joints=bedding(surface,base,footprint,vec3(0.));
        float resolved=1.-smoothstep(.055,.34,footprint);
        grad+=joints.slope*(.61*resolved);
        mineral.ratio*=mix(1.,joints.ratio,.66*resolved);
        mineral.relief+=resolved*(joints.relief-.5)*.44;
    }
    vec3 diffuse=incident(base);
    vec3 n=normalize(base+grad-base*dot(base,grad));
    vec3 gneiss=mix(vec3(.115,.114,.107),vec3(.181,.166,.134),phase.z);
    float wet=light.w;
    float crust=0.;
    if(bank) {
        // The water line crosses the mesh in metres. The lower stain
        // follows the mineral relief while the upper splash edge has a
        // much longer range on the exposed coast than on inland lakes.
        float z=shore.x+(axes*local.xyz).z;
        float breakUp=(mineral.relief-.57)*mix(.19,.42,shore.y);
        float edge=min(.35,footprint);
        float top=mix(.28,1.44,shore.y)+breakUp;
        wet=1.-smoothstep(.025-edge,max(.1,top)+edge,z);
        float stain=smoothstep(.025-edge,.13+edge,z-breakUp)*
                    (1.-smoothstep(.27-edge,.74+edge,z-breakUp))*shore.y;
        gneiss*=mix(vec3(1.),vec3(.46,.51,.41),stain);
        float iron=smoothstep(.55,.93,mineral.relief)*smoothstep(.49-edge,.8+edge,z)*
                   (1.-smoothstep(1.07-edge,1.68+edge,z))*shore.y;
        gneiss*=mix(vec3(1.),vec3(1.59,1.17,.73),iron);
    } else {
        // Dry, stable blocks can retain a crust in protected joints.
        // Couple it to cleavage and grain, then average the coverage
        // as the material footprint spans several centimetres.
        float growth=smoothstep(.04,.74,base.z);
        float age=smoothstep(.08,.84,phase.y);
        float fraction=age*(.19+.23*growth)*(1.-wet)*(1.-smoothstep(.5,.91,phase.w));
        float threshold=.36*(fraction-.5);
        float edge=.041+min(.13,1.85*width);
        float spot=1.-smoothstep(threshold-edge,threshold+edge,rind);
        crust=mix(spot,fraction,smoothstep(.015,.095,width));
        crust*=smoothstep(0.,.065,fraction);
        vec3 patina=mix(vec3(.29,.33,.41),vec3(.68,.65,.39),growth*phase.x);
        gneiss*=mix(vec3(1.),patina,crust);
        mineral.ratio=mix(mineral.ratio,1.,.51*crust);
    }
    vec3 stoneColor=gneiss*clamp(mineral.ratio,.27,2.1)*light.z*(1.-.48*wet);
    float visible=light.y*tangentVisibility(base,n,sun.xyz);
    vec3 beam=direct.rgb*(visible*max(0.,dot(n,sun.xyz))*.318309886);
    vec3 sparkle=normalize(n+.69*mineral.slope);
    float specular=geologyShine(n,-point/max(.01,d),sun.xyz,sparkle,footprint,wet,0.,crust);
    vec3 reflected=stoneColor*(diffuse+beam)+direct.rgb*(specular*visible);
    vec2 uv=gl_FragCoord.xy*limits.zw;
    result=shoreAtmosphere(point,uv,reflected);
}
