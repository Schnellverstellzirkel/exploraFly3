#ifndef EXPLORA_EROSION_GLSL
#define EXPLORA_EROSION_GLSL
// Include after grid.glsl. Absolute cell coordinates, fixed hydrology.
// Use erosionHeight for sub-grid vertices only. A single fixed level (m)
// needs just the DTM. Use the existing R8 lake mask to protect every basin.
// See research/erosion/README.md for the bounds, derivatives and measurements.

struct ErosionPatch { vec4 z, tx, ty; };

// Corner order SW SE NW NE. Return value and the two partial derivatives.
vec3 erosionBilinear(vec4 z,vec2 p) {
    vec2 h=mix(z.xz,z.yw,p.x);
    return vec3(mix(h.x,h.y,p.y),mix(z.y-z.x,z.w-z.z,p.y),h.y-h.x);
}

// Tangents face into this patch. Reject opposite signs, then cap at
// 3/2 of the smaller secant so all Bezier controls stay inside its range.
// At full deformation a secant d becomes at least d²/2 up to d=1,
// then at least d-1/2. Store the reduction needed to keep the second cap.
vec4 erosionTangent(vec4 a,vec4 b,out vec4 reduction) {
    vec4 s=a+b;
    vec4 d=.5*max(abs(s)-abs(a-b),0.);
    vec4 tangent=clamp(.5*s,-1.5*d,1.5*d);
    vec4 t=min(d,1.);
    vec4 cap=1.5*(d-t*(1.-.5*t));
    reduction=tangent-clamp(tangent,-cap,cap);
    return tangent;
}

vec3 erosionCubic(ErosionPatch patchData,vec2 p) {
    vec2 t=p*(1.-p);
    vec2 s=p*p*(3.-2.*p);
    vec3 h=erosionBilinear(patchData.z,s);
    vec3 a=erosionBilinear(patchData.tx,vec2(p.x,s.y));
    vec3 b=erosionBilinear(patchData.ty,vec2(s.x,p.y));
    vec2 grad=t*(6.*(h.yz+t.yx*vec2(b.y,a.z))+vec2(a.y,b.z))
              +(1.-2.*p)*vec2(a.x,b.x);
    return vec3(h.x+dot(t,vec2(a.x,b.x)),grad);
}

// Four PCG permutations per layer generate two bounded channels.
mat2x3 erosionNoise(vec2 origin,vec2 f,mat2 r,uint layer) {
    // Split whole and fractional phase before the rotation. Integer-cell
    // products with dyadic coefficients are exact across the full atlas.
    vec2 offset=r*origin;
    vec2 q=fract(offset)+r*f;
    uvec2 pos=uvec2(ivec2(floor(q)+floor(offset)));
    const uint dx=747796405u,dy=0x9e3779b9u;
    uint seed=dx*pos.x+dy*pos.y+0x85ebca77u*layer+2891336453u;
    uvec4 h=seed+uvec4(0u,dx,dy,dx+dy);
    h=((h>>((h>>28u)+4u))^h)*277803737u;
    h^=h>>22u;
    vec2 t=fract(q);
    vec2 s=t*t*(3.-2.*t);
    vec2 ds=6.*t*(1.-t);
    vec3 x=erosionBilinear((vec4(h&65535u)-32767.5)*(1./32768.),s);
    vec3 y=erosionBilinear((vec4(h>>16u)-32767.5)*(1./32768.),s);
    x.yz=(x.yz*ds)*r;
    y.yz=(y.yz*ds)*r;
    return mat2x3(x,y);
}

vec4 erosionGather(sampler2D heights,vec2 uv) {
    // Preserve the integer water thresholds and constant planes.
    return roundEven(textureGather(heights,uv,0)*65535.)*(1./16.)-128.;
}

// Return height, east gradient, north gradient in metres and m/m.
vec3 erosionPatch(sampler2D heights,GridFrame grid,vec2 cell,float waterLevel,vec4 lake) {
    vec2 origin=floor(cell);
    vec2 f=cell-origin;
    vec2 inv=grid.anchor.zw;
    vec4 a=erosionGather(heights,origin*inv);
    vec4 b=erosionGather(heights,(origin+vec2(2,0))*inv);
    vec4 c=erosionGather(heights,(origin+vec2(0,2))*inv);
    vec4 d=erosionGather(heights,(origin+2.)*inv);
    vec4 z=vec4(a.y,b.x,c.z,d.w);
    vec4 outerX=vec4(a.x,b.y,c.w,d.z);
    vec4 outerY=vec4(a.z,b.w,c.y,d.x);
    vec4 corners=vec4(a.w,b.z,c.x,d.y);
    float minZ=min(min(z.x,z.y),min(z.z,z.w));
    float maxZ=max(max(z.x,z.y),max(z.z,z.w));
    // Match the three integer height steps used by Lakes::find. Retain the
    // same bilinear shoreline, including in otherwise steep mixed cells.
    const float edge=3./16.;
    vec3 linear=erosionBilinear(z,f);
    if(minZ<=edge || (minZ<=waterLevel+edge && maxZ>=waterLevel-edge)
                  || all(greaterThan(lake,vec4(0)))) {
        return vec3(linear.x,linear.yz/grid.eye.w);
    }
    vec4 low=min(min(outerX,outerX.zwxy),min(outerY,outerY.yxwz));
    low=min(min(low,corners),vec4(minZ));
    vec4 guard=max(lake,step(low,vec4(edge)));
    if(waterLevel>0.) {
        vec4 high=max(max(outerX,outerX.zwxy),max(outerY,outerY.yxwz));
        high=max(max(high,corners),vec4(maxZ));
        guard=max(guard,step(low,vec4(waterLevel+edge))*step(vec4(waterLevel-edge),high));
    }

    // Work in 8 m intervals, relative to the southwest vertex.
    vec4 ax=(z-outerX)*.125,bx=(z.yxwz-z)*.125;
    vec4 ay=(z-outerY)*.125,by=(z.zwxy-z)*.125;
    vec4 ex,ey;
    vec4 tx=erosionTangent(ax,bx,ex),ty=erosionTangent(ay,by,ey);
    vec2 t=f*(1.-f);
    vec2 s=f*f*(3.-2.*f);
    vec4 curvature=8.*(abs(ax-bx)+abs(ay-by));
    vec4 slope2=.16*((ax+bx)*(ax+bx)+(ay+by)*(ay+by));
    vec3 amp=erosionBilinear(curvature/(curvature*(1.+.04*slope2)+.5),s);
    vec3 strength=erosionBilinear(.875*slope2*curvature/((1.+slope2)*(curvature+.5)),s);
    amp.yz*=6.*t;
    strength.yz*=6.*t;

    // Alternating the sign of f(1-f) matches derivatives at cell boundaries.
    // The odd cubic restores power near the edges while keeping |shift|<=1.
    mat2x3 n=erosionNoise(origin,f,mat2(3.375,-1.5625,1.5625,3.375),0u);
    vec2 warp=vec2(n[0].x,n[1].x);
    vec2 parity=1.-2.*vec2(ivec2(origin)&1);
    vec2 envelope=1.-2.5*t;
    vec2 drive=parity*amp.x*warp;
    vec2 signal=envelope*drive;
    vec2 slide=signal*(1.5-.5*signal*signal);
    vec2 p=f+t*slide;

    // A second field shifts the level sets of an increasing height transform.
    // Transform corners and tangents, interpolate, then invert analytically.
    vec3 phase=1.75*erosionNoise(origin,f,mat2(.375,.25,-.25,.375),13u)[0];
    phase.x+=2.*fract(z.x*.0625);
    vec4 local=(z-z.x)*.125;
    vec4 q=local+phase.x;
    vec4 signAt=1.-2.*vec4(ivec4(floor(q))&1);
    vec4 shift=signAt*fract(q)*(1.-fract(q));
    float beta=strength.x;
    ErosionPatch shape=ErosionPatch(local+beta*shift,tx-beta*ex,ty-beta*ey);
    vec3 h=erosionCubic(shape,p);
    float v=h.x+phase.x;
    float bandSign=1.-2.*float(int(floor(v))&1);
    float w=beta*bandSign,r=fract(v);
    float u=2.*r/((1.+w)+sqrt((1.+w)*(1.+w)-4.*w*r));

    // Chain rule for the horizontal warp and the implicit vertical inverse.
    vec2 gain=1.5*t*(1.-signal*signal);
    vec2 ds=h.yz*parity*gain*envelope;
    h.yz+=h.yz*(1.-2.*f)*(slide-2.5*gain*drive)+dot(ds,warp)*amp.yz
       +amp.x*(ds.x*n[0].yz+ds.y*n[1].yz);
    float corr=erosionCubic(ErosionPatch(shift,-ex,-ey),p).x;
    float tilt=erosionBilinear(signAt*(1.-2.*fract(q)),p*p*(3.-2.*p)).x;
    float slope=bandSign*(1.-2.*u);
    h.yz+=(corr-bandSign*u*(1.-u))*strength.yz+beta*(tilt-slope)*phase.yz;
    h.yz*=8./(1.+beta*slope);
    h.x=z.x+8.*(h.x+(u-r));

    vec3 shore=erosionBilinear(guard,s);
    vec2 grad=mix(h.yz,linear.yz,shore.x)+(linear.x-h.x)*shore.yz*(6.*t);
    float height=all(equal(f,vec2(0)))?z.x:mix(h.x,linear.x,shore.x);
    return vec3(height,grad/grid.eye.w);
}

vec3 erosionSurface(sampler2D heights,GridFrame grid,vec2 cell,float waterLevel) {
    return erosionPatch(heights,grid,cell,waterLevel,vec4(0));
}

// Each corner carries a fixed 0/1 guard. The 5x5 positive filter of
// Lakes::find makes all four guards 1 in every cell crossing the .448 mask.
vec4 erosionLakes(sampler2D lakes,GridFrame grid,vec2 cell) {
    vec4 water=textureGather(lakes,(floor(cell)+1.)*grid.anchor.zw,0);
    return vec4(greaterThan(water.wzxy,vec4(0)));
}

vec3 erosionSurface(sampler2D heights,GridFrame grid,vec2 cell,sampler2D lakes) {
    return erosionPatch(heights,grid,cell,0.,erosionLakes(lakes,grid,cell));
}

float erosionHeight(sampler2D heights,GridFrame grid,vec2 cell,float waterLevel) {
    // A collapsing sub-grid edge and an unrefined patch must use an identical
    // evaluation at their shared control vertices, including device roundoff.
    if(all(equal(cell,floor(cell))))return elevation(heights,grid,cell);
    return erosionSurface(heights,grid,cell,waterLevel).x;
}

float erosionHeight(sampler2D heights,GridFrame grid,vec2 cell,sampler2D lakes) {
    if(all(equal(cell,floor(cell))))return elevation(heights,grid,cell);
    vec4 guard=erosionLakes(lakes,grid,cell);
    if(all(greaterThan(guard,vec4(0))))return elevation(heights,grid,cell);
    return erosionPatch(heights,grid,cell,0.,guard).x;
}
#endif
