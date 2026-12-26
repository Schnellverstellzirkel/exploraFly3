// Linear surface-gradient moments, filtered before constructing a new
// normal. A scalar second moment also keeps the two mip levels coherent.
layout(binding=7) uniform sampler2D finishMap;

// Quintic 2D value noise returning (value in [-1,1], d/dx, d/dy).
// Analytic derivatives avoid nested dFdx/dFdy quad stepping on curved parts.
vec3 microNoiseGrad(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * f * (f * (f * 6. - 15.) + 10.);
    vec2 du = 30. * f * f * (f * (f - 2.) + 1.);
    uvec2 c = uvec2(ivec2(i));
    const uint k1 = 1597334677u, k2 = 3812015801u;
    uvec4 h = c.x * k1 + c.y * k2 + uvec4(0u, k1, k2, k1 + k2);
    h ^= h >> 16u;
    h *= 2246822519u;
    h ^= h >> 13u;
    vec4 v = vec4(h >> 8u) * (2. / 16777216.) - 1.;
    float a = v.x, b = v.y - v.x, e = v.z - v.x, d = v.x - v.y - v.z + v.w;
    return vec3(a + b * u.x + e * u.y + d * u.x * u.y,
                du * vec2(b + d * u.y, e + d * u.x));
}

// Fast JCGT PCG 2D->4D hash in [0,1). Zero trigonometric divergence.
vec4 microHash4(vec2 p) {
    uvec2 v = uvec2(ivec2(floor(p)));
    uvec4 h = uvec4(v.x, v.y, v.x ^ 0x9e3779b9u, v.y ^ 0x7f4a7c15u);
    h = h * 1664525u + 1013904223u;
    h.x += h.y * h.w;
    h.y += h.z * h.x;
    h.z += h.x * h.y;
    h.w += h.y * h.z;
    h ^= h >> 16u;
    h.x += h.y * h.w;
    h.y += h.z * h.x;
    h.z += h.x * h.y;
    h.w += h.y * h.z;
    return vec4(h >> 8u) * (1. / 16777216.);
}

// Single-cell isotropically rotated curvilinear micro-scratch layer.
// Every cell hashes its own random 360-degree orientation and smooth bend
// so scratches never share a visible grid direction or clip at cell edges.
// Returns vec4(area-filtered coverage, signed slope.x, signed slope.y, tanAngle).
vec4 microScratchIso(vec2 q, float cellSize, float halfW, float px, float density) {
    vec2 u = q / cellSize;
    vec2 id = floor(u);
    vec2 f = fract(u) - .5;
    vec4 r = microHash4(id);
    if (r.w > density) return vec4(0.);
    // Random full-circle orientation per cell.
    float ang = 6.2831853 * r.x;
    float ca = cos(ang), sa = sin(ang);
    // Jittered cell-interior centre keeping full arc clear of cell borders.
    vec2 jitter = (r.yz - .5) * .28;
    vec2 fl = mat2(ca, sa, -sa, ca) * (f - jitter);
    float span = mix(.16, .34, fract(r.x * 13.37));
    float ay = abs(fl.y);
    if (ay >= span) return vec4(0.);
    float bend = (fract(r.y * 17.13) - .5) * .85;
    float cx = bend * (fl.y * fl.y - .03);
    float dist = (fl.x - cx) * cellSize;
    float w = max(px, 1.e-6);
    float cov = clamp((halfW + .5 * w - abs(dist)) / w, 0., min(1., 2. * halfW / w));
    if (cov <= 0.) return vec4(0.);
    float env = smoothstep(span, span * .28, ay);
    float strength = (.55 + .45 * fract(r.z * 23.17)) * env * cov;
    float side = clamp(dist / max(halfW + .5 * w, 1.e-5), -1., 1.);
    vec2 normalDir = vec2(ca, sa) * (side * strength);
    return vec4(strength, normalDir.x, normalDir.y, ang + atan(2. * bend * fl.y));
}

// Single-cell directional curvilinear micro-scratch layer (for wiping arcs
// or slide wear along a known axis).
// Returns vec3(area-filtered coverage, signed cross-groove slope, curve tilt).
vec3 microScratchLayer(vec2 q, vec2 cell, float halfW, float px, float density) {
    vec2 u = q / cell;
    vec2 id = floor(u);
    vec2 f = fract(u) - .5;
    vec4 r = microHash4(id);
    if (r.w > density) return vec3(0.);
    float span = mix(.20, .42, r.x);
    float ay = abs(f.y);
    if (ay >= span) return vec3(0.);
    float off = (r.y - .5) * .40;
    float bend = (r.z - .5) * .32;
    float tilt = (fract(r.x * 17.31) - .5) * .26;
    float cx = off + tilt * f.y + bend * (f.y * f.y - .07);
    float dist = (f.x - cx) * cell.x;
    float w = max(px, 1.e-6);
    float cov = clamp((halfW + .5 * w - abs(dist)) / w, 0., min(1., 2. * halfW / w));
    if (cov <= 0.) return vec3(0.);
    float env = smoothstep(span, span * .32, ay);
    float strength = (.55 + .45 * fract(r.y * 23.17)) * env;
    float side = clamp(dist / max(halfW + .5 * w, 1.e-5), -1., 1.);
    float slope = (tilt + 2. * bend * f.y) * (cell.x / cell.y);
    return vec3(cov * strength, side * cov * strength, slope);
}

void applyPaint(inout vec3 base,inout float rough,inout vec3 n,vec3 p,vec3 localN){
    // All three faces share one field. Blend gradients in object space,
    // then project onto the tangent plane once. No seams at UV poles.
    p*=.63;
    vec3 dpdx=dFdx(p),dpdy=dFdy(p);
    vec3 weight=localN*localN;
    weight*=weight;
    weight*=weight;
    weight/=dot(weight,vec3(1));
    vec4 x=vec4(0),y=vec4(0),z=vec4(0);
    if(weight.x>.0002)x=textureGrad(finishMap,p.yz,dpdx.yz,dpdy.yz)*255.;
    if(weight.y>.0002)y=textureGrad(finishMap,p.zx,dpdx.zx,dpdy.zx)*255.;
    if(weight.z>.0002)z=textureGrad(finishMap,p.xy,dpdx.xy,dpdy.xy)*255.;
    vec2 syz=weight.x*(x.rg-128.);
    vec2 szx=weight.y*(y.rg-128.);
    vec2 sxy=weight.z*(z.rg-128.);
    vec3 slope=vec3(szx.y+sxy.x,syz.x+sxy.y,syz.y+szx.x)/560.;

    // Millimetre-scale baked-enamel orange-peel stipple & sparse isotropic
    // hairline scuffs, analytically band-limited to preserve distant appearance.
    float px = max(length(dpdx), length(dpdy));
    float microVar = 0.;
    if (px < .0075) {
        vec3 an = abs(localN);
        vec2 uv = (an.x >= an.y && an.x >= an.z) ? p.yz
                : (an.y >= an.z) ? p.zx : p.xy;
        float keepFine = exp2(-2.3732 * (260. * px) * (260. * px));
        vec3 g1 = microNoiseGrad(uv * 260.);
        vec2 mSlope = (.018 * keepFine) * g1.yz;
        microVar += .00032 * (1. - keepFine * keepFine);
        if (px < .0028) {
            vec4 s1 = microScratchIso(uv, .026, .00014, px, .28);
            if (s1.x > 0.) {
                mSlope += .075 * s1.yz;
                base *= 1. + .085 * s1.x;
                microVar += .0016 * s1.x;
            }
        }
        vec3 mObj = (an.x >= an.y && an.x >= an.z) ? vec3(0., mSlope.x, mSlope.y)
                  : (an.y >= an.z) ? vec3(mSlope.y, 0., mSlope.x)
                  : vec3(mSlope.x, mSlope.y, 0.);
        slope += mObj;
        base *= 1. + .018 * g1.x * keepFine;
    } else {
        microVar = .00032;
    }

    slope-=localN*dot(localN,slope);
    n=normalize(n+bodyAxes()*slope);
    vec2 response=weight.x*x.ba+weight.y*y.ba+weight.z*z.ba;
    float ratio=response.x/128.;
    base*=ratio*ratio;
    float a=rough*rough;
    const float ref=.35*.35;
    float a2=a*a+response.y/3200.-ref*ref-dot(slope,slope)+microVar;
    rough=sqrt(sqrt(clamp(a2,.0016,1.)));
}
