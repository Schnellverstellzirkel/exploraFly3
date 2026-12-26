#include "lanes.glsl"

// Integrate repeating paint along the road, including subpixel dashes.
float laneDash(float metres,float width,float period,float fraction) {
    vec2 x=(metres+vec2(.5,-.5)*width)/period;
    vec2 v=floor(x)*fraction+min(fract(x),vec2(fraction));
    return clamp((v.x-v.y)*period/width,0.,1.);
}

// The survey records a constant width for each span. Integrate a tent
// over arc length through the join to reconstruct a continuous width.
// The CDF difference is invariant under splitting a straight span. The
// finite support is inside the index guard, even at a 32 m boundary.
float laneTaper(uint header, vec2 q, vec2 axis, float radius) {
    vec2 moment=vec2(0.);
    for(uint i=0u;i<(header&255u);++i) {
        uvec2 s=lanes[(header>>8u)+i];
        if((laneKind(s)&6u)!=4u)continue;
        vec4 a=laneEnds(s);
        vec2 v=a.zw-a.xy;
        float len2=max(dot(v,v),.0001);
        vec2 t=v*inversesqrt(len2);
        float alignment=abs(dot(t,axis));
        float w=smoothstep(.80,.98,alignment);
        vec2 u=q-a.xy;
        float lateral=abs(dot(u,vec2(-t.y,t.x)));
        float dx=max(0.,lateral-laneRadius(s));
        w*=1.-smoothstep(1.,3.9,dx);
        vec2 p=clamp(vec2(dot(-u,t),dot(v-u,t))*(1./5.),-1.,1.);
        vec2 cdf=p*(1.-.5*abs(p));
        moment+=vec2(laneRadius(s),1.)*(w*(cdf.y-cdf.x));
    }
    return moment.y>.001?moment.x/moment.y:radius;
}

// Input pixel scale is d*2*tan(vfov/2)/height before grazing-angle inflation.
// Shading happens on the actual terrain hit. Near details, the two angular
// derivatives carry a full anisotropic footprint, including camera bank.
float laneSurface(int region,vec2 p,vec3 point,vec3 macro,float pixelScale,float snow,
                  inout vec3 albedo,inout vec3 normal) {
    uint header=laneHeader(region,p);
    if(header==0u)return 0.;
    vec2 q=mod(p,32.);
    uvec2 segment;
    float gap=laneNearest(header,q,false,segment);
    if(gap>=6.6)return 0.;
    vec4 ab=laneEnds(segment);
    vec2 t=normalize(ab.zw-ab.xy);
    vec2 across=vec2(-t.y,t.x);
#ifdef PANORAMA
    // Unit tangent basis of the stereographic airframe probes. The sign
    // comes from the hemisphere, including its overlapping outer margin.
    vec3 ray=normalize(point-wingCentre.xyz);
    float face=gl_GlobalInvocationID.x<uint(imageSize(result).x)/2u?1.:-1.;
    float k=1.+face*ray.z;
    vec3 pole=vec3(ray.xy/k,face);
    vec3 u=vec3(1.,0.,0.)-ray.x*pole;
    vec3 v=vec3(0.,1.,0.)-ray.y*pole;
    float scale=pixelScale*k/(1.+abs(ray.z));
#else
    vec3 ray=normalize(point);
#ifdef MIRRORED
    Lens camera=mirrorLens;
#else
    Lens camera=lens;
#endif
    float scale=pixelScale*max(.001,dot(ray,camera.forward.xyz));
    vec3 u=camera.right.xyz,v=camera.up.xyz;
#endif
    vec2 alongRay=ray.xy/max(.025,-dot(ray,macro));
    vec2 dx=scale*(u.xy+alongRay*dot(u,macro));
    vec2 dy=scale*(v.xy+alongRay*dot(v,macro));
    vec2 spans=abs(vec2(dot(across,dx),dot(across,dy)));
    LaneFilter filterBox=laneFilter(spans);
    // Max lateral displacement .382 m, plus at most sqrt(6)*.21 m
    // filter broadening on the softest margins. The 6 m support cap
    // still keeps the final extent inside the cell guard.
    if(gap>filterBox.halfSpan+.90)return 0.;
    float radius=laneRadius(segment);
    float d=radius+gap;
    uint kind=laneKind(segment);
    if((kind&6u)==4u && (header&255u)>1u) {
        radius=laneTaper(header,q,t,radius);
    }
    float contribution=(1.-smoothstep(8.,20.,spans.x+spans.y))*(1.-snow);
    if(kind<6u) {
#ifdef MIRRORED
        float groundH=point.z+2.*options.z-grid.eye.z+dropAt(point.xy);
#else
        float groundH=grid.eye.z+point.z+dropAt(point.xy);
#endif
        // Clean shoreline fade so downhill road verges never paint underwater.
        contribution*=smoothstep(-.02,.25,groundH);
        if(contribution<=.001)return 0.;
    }
    float jagged=0.;
    float gravel=1.;
    float variation=0.;
    vec3 target=macro;
    float chips=0.;
#ifndef MIRRORED
    // Reuse two octaves of the prefiltered mineral aggregate. BA encode
    // sqrt(reflectance ratio)/2 and height. Preserve their DC components.
    if(pixelScale<2.) {
        float span=min(3.*pixelScale,max(length(dx),length(dy)));
        float lod=log2(max(.01,1024.*span));
        const vec4 mean=vec4(130,127,126,147)/255.;
        vec4 a=textureLod(stone,p/89.,lod-log2(89.))-mean;
        variation=clamp(2.7*a.a,-.5,.5)*(1.-smoothstep(.75,2.,pixelScale));
        jagged=variation*(kind<=2u||kind>=6u?.37:.041);
        gravel+=a.b*.96;
        if(pixelScale<.37) {
            vec4 b=textureLod(stone,vec2(p.y,-p.x)/7.1,lod-log2(7.1))-mean;
            float sharp=1.-smoothstep(.07,.37,pixelScale);
            chips=sharp*b.a;
            jagged+=chips*(kind<=2u||kind>=6u?.34:.025);
            gravel+=sharp*b.b*(kind<=2u?2.45:.87);
            vec3 slope=vec3(-b.g,b.r,0.)*sharp*(kind<=2u?.91:.38);
            target+=slope-macro*dot(macro,slope);
        }
    }
#endif
    // Disturbance at the boundary broadens the core. Match its variance to
    // two independent box axes, retaining the exact straight-road filter.
    float soft=(kind<=2u?.12:kind>=6u?.21:0.);
    LaneFilter edgeFilter=laneFilter(sqrt(spans*spans+vec2(6.*soft*soft)));
    float core=laneStrip(edgeFilter,d,max(.065,radius+jagged));
    float alpha=core;
    float rut=0.;
    vec3 tint;
    if(kind>=6u) {
        // A shallow wet bed plus an unresolved aerated fraction. Whitewater
        // coverage depends on discharge and roughness, here only estimated.
        float grade=clamp(abs(dot(macro.xy,t)),0.,1.);
        float foam=smoothstep(.04,.40,grade)*(.54+variation*.35);
        vec3 bed=clamp(albedo,vec3(.045),vec3(.195))*vec3(.47,.65,.76);
        tint=mix(bed,vec3(.29,.34,.37),foam);
        // Keep submerged gravel distinctly darker in the margins.
        float thalweg=laneStrip(edgeFilter,d,radius*.65);
        tint*=.84+.25*min(core,thalweg)/max(.001,core);
    } else if(kind<=2u) {
        // Compacted wheel strips let a grassy strip show through between
        // them. Integrate both borders before compositing at altitude.
        if(kind==0u) {
            tint=vec3(.176,.15,.107);
            alpha*=.72;
        } else {
            float centre=min(.83,.56*radius)+.10*variation+.05*chips;
            float tread=.225+.12*variation;
            float wheel=laneStrip(edgeFilter,d,centre+tread)-laneStrip(edgeFilter,d,centre-tread);
            float bed=laneStrip(edgeFilter,d,.79*radius+jagged);
            float compaction=kind==1u?.22:.65;
            alpha=compaction*(.64*bed+.36*core)+(1.-compaction)*min(core,wheel);
            float worn=wheel/max(.001,alpha);
            tint=mix(vec3(.171,.155,.132),vec3(.199,.178,.147),clamp(worn,0.,1.));
#ifndef MIRRORED
            if(pixelScale<.48) {
                // Approximate the derivative of two 23-38 mm deep ruts.
                // Each depth has a Gaussian profile across the tyre path.
                float x=(d-centre)*5.5;
                rut=(kind==1u?.209:.1265)*x*exp2(-.721348*x*x);
                rut*=1.-smoothstep(.07,.48,spans.x+spans.y);
            }
#endif
        }
    } else {
        float verge=laneStrip(filterBox,d,radius+.34);
        alpha=verge;
        float asphalt=core/max(.0001,verge);
        tint=mix(vec3(.182,.162,.126),vec3(.112,.111,.106),asphalt);
#ifndef MIRRORED
        // A 2-bit profile and 7-bit phase share the old 9-bit field.
        // Left and right edges currently follow one symmetric profile.
        uint profile=(segment.y>>29u)&3u;
        bool centreline=kind==5u;
        if((centreline||(kind==4u&&profile!=0u))&&core>0.) {
            float period=centreline?12.:6.;
            float phase=float((segment.y>>22u)&127u)*(period/128.)+dot(q-ab.xy,t);
            float span=max(.01,abs(dot(dx,t))+abs(dot(dy,t)));
            float halfPaint=profile==(centreline?1u:2u)?.075:.05;
            float edge=laneStrip(filterBox,d,radius-.25+halfPaint)
                      -laneStrip(filterBox,d,radius-.25-halfPaint);
            if(!centreline&&profile!=3u)edge*=laneDash(phase,span,6.,.5);
            float centre=0.;
            if(centreline) {
                if(profile==3u) {
                    centre=laneStrip(filterBox,d,.15)-laneStrip(filterBox,d,.05);
                } else {
                    centre=laneStrip(filterBox,d,halfPaint)
                          *laneDash(phase,span,12.,profile==2u?.25:.75);
                }
            }
            tint+=(vec3(.47,.47,.45)*edge+vec3(.50,.29,.018)*centre)/max(.0001,verge);
        }
#endif
    }
#ifndef MIRRORED
    if(kind>0u&&kind<6u&&pixelScale<.78) {
        float dir=clamp(dot(q-ab.xy,across)*4.,-1.,1.);
        float slope=kind<=2u?.042:.027;
        float fall=clamp(dot(macro.xy,across),-.12,.12);
        target.xy+=across*((slope-rut)*dir-fall)*(1.-smoothstep(.18,.78,pixelScale));
    }
#endif
    alpha=clamp(alpha*contribution,0.,1.);
    albedo=mix(albedo,tint*clamp(gravel,.26,1.68),alpha);
    normal=normalize(mix(normal,target,alpha*(kind>=3u?.88:.51)));
    return alpha;
}
