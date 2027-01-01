#ifndef WEATHERING_GLSL
#define WEATHERING_GLSL

// Shared surface wear for paint, aluminium, fabric and trim.

const mat2 weatherRot37  = mat2( 0.7986355,  0.6018150, -0.6018150,  0.7986355);
const mat2 weatherRotN41 = mat2( 0.7547096, -0.6560590,  0.6560590,  0.7547096);
const mat2 weatherRot67  = mat2( 0.3907311,  0.9205049, -0.9205049,  0.3907311);

// Trig-free 2D hashes: uniform across arbitrary metric coordinates with no sin() drift.
float weatherHash(vec2 p){
    vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

vec2 weatherHash2(vec2 p){
    vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.xx + q.yz) * q.zy);
}

// 3 independent pseudo-random floats from a 2D cell in one hash evaluation.
vec3 weatherHash23(vec2 p){
    vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yxz + 33.33);
    return fract((q.xxy + q.yzz) * q.zyx);
}

// Analytic variance attenuation for a noise layer given its projected cell footprint.
float weatherFilter(float footprintCells){
    return inversesqrt(1.0 + 3.2 * footprintCells * footprintCells);
}

// Fast 2D scalar value noise in [-1, 1] (vectorized 4-corner hash, bit-identical).
float weatherNoise2(vec2 p){
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    vec2 i1 = i + 1.0;
    vec2 fx = fract(vec2(i.x, i1.x) * 0.1031);
    vec2 fy = fract(vec2(i.y, i1.y) * 0.1030);
    vec2 fz = fract(vec2(i.x, i1.x) * 0.0973);
    vec4 qx = fx.xyxy;
    vec4 qy = fy.xxyy;
    vec4 qz = fz.xyxy;
    vec4 d4 = qx * (qy + 33.33) + qy * (qz + 33.33) + qz * (qx + 33.33);
    vec4 h = fract(((qx + d4) + (qy + d4)) * (qz + d4));
    return mix(mix(h.x, h.y, u.x), mix(h.z, h.w, u.x), u.y) * 2.0 - 1.0;
}

// Smooth 2D value noise in [-1, 1] with analytic derivatives (value, df/dx, df/dy).
vec3 weatherNoiseGrad2(vec2 p){
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    vec2 du = 6.0 * f * (1.0 - f);
    vec2 i1 = i + 1.0;
    vec2 fx = fract(vec2(i.x, i1.x) * 0.1031);
    vec2 fy = fract(vec2(i.y, i1.y) * 0.1030);
    vec2 fz = fract(vec2(i.x, i1.x) * 0.0973);
    vec4 qx = fx.xyxy;
    vec4 qy = fy.xxyy;
    vec4 qz = fz.xyxy;
    vec4 d4 = qx * (qy + 33.33) + qy * (qz + 33.33) + qz * (qx + 33.33);
    vec4 h = fract(((qx + d4) + (qy + d4)) * (qz + d4));
    float k0 = h.x;
    float k1 = h.y - h.x;
    float k2 = h.z - h.x;
    float k3 = h.x - h.y - h.z + h.w;
    float val = k0 + k1 * u.x + k2 * u.y + k3 * u.x * u.y;
    return vec3(val * 2.0 - 1.0, 2.0 * du.x * (k1 + k3 * u.y), 2.0 * du.y * (k2 + k3 * u.x));
}

// Analytically Gaussian-filtered 3D phase-modulated wavelet returning (sin, cos) * atten.
vec2 weatherWave3(vec3 p, vec3 fp, vec3 k, float phase){
    float w = dot(fp, abs(k));
    float w2 = w * w;
    if(w2 > 135.0) return vec2(0.0);
    float att = w2 < 0.04 ? (1.0 - 0.04166667 * w2) : exp2(-0.060112 * w2);
    float phi = dot(p, k) + phase;
    return vec2(sin(phi), cos(phi)) * att;
}

float weatherWave3Sin(vec3 p, vec3 fp, vec3 k, float phase){
    float w = dot(fp, abs(k));
    float w2 = w * w;
    if(w2 > 135.0) return 0.0;
    float att = w2 < 0.04 ? (1.0 - 0.04166667 * w2) : exp2(-0.060112 * w2);
    return sin(dot(p, k) + phase) * att;
}

float weatherWave3Cos(vec3 p, vec3 fp, vec3 k, float phase){
    float w = dot(fp, abs(k));
    float w2 = w * w;
    if(w2 > 135.0) return 0.0;
    float att = w2 < 0.04 ? (1.0 - 0.04166667 * w2) : exp2(-0.060112 * w2);
    return cos(dot(p, k) + phase) * att;
}

// Orthonormal tangent basis around normal n (continuous, branch-free).
void weatherBasis(vec3 n, out vec3 T, out vec3 B){
    vec3 ref = abs(n.z) < 0.92 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    T = normalize(cross(ref, n));
    B = cross(n, T);
}

// ============================================================================
// Aged Painted Metal Enamel (Oil-Canning, Orange Peel, Aperiodic Scuffs/Chips)
// ============================================================================
struct EnamelWeather {
    vec3 normalPerturb; // Tangent-plane subtle oil-canning + sprayed-enamel orange peel
    float roughDelta;   // Matte-vs-burnished micro-scuff & chalking roughness offset
    vec3 albedoMult;    // Subtle tonal mottling & scuff variation
    float chalk;        // Sun-baked carrier-salt chalking veil [0..1]
    float edgeChip;     // True aperiodic organic paint-chip / boot-scuff wear [0..1]
};

EnamelWeather agedEnamel(vec3 p, vec3 n, float wear, bool needChip){
    EnamelWeather e;
    vec3 fp = fwidth(p);

    // Broad aperiodic UV-bleaching mottle & subtle stressed-skin oil-canning (~35 cm).
    const vec3 kM1  = vec3( 2.7, -1.9,  3.1);
    const vec3 kM2  = vec3(-5.3,  4.1,  2.3);
    const vec3 kOil = vec3(11.6,  5.2, -9.8);
    float wM1x = weatherWave3Sin(p, fp, kM1,  0.7);
    float wM2x = weatherWave3Sin(p, fp, kM2,  1.45 * wM1x + 2.1);
    vec2 wOil  = weatherWave3(p, fp, kOil, 1.35 * wM2x - 0.90 * wM1x);
    float mottle = wM1x * 0.48 + wM2x * 0.34 + wOil.x * 0.18;

    // Fine 3-scale sprayed-enamel orange peel with non-aligned incommensurate vectors.
    const vec3 kO1 = vec3( 43.0, -37.0,  51.0);
    const vec3 kO2 = vec3(-89.0,  73.0, -64.0);
    const vec3 kO3 = vec3(142.0, 118.0, -153.0);
    vec2 wO1  = weatherWave3(p, fp, kO1, 2.1 * wM2x + 1.1 * wOil.x);
    vec2 wO2  = weatherWave3(p, fp, kO2, 1.7 * wO1.x - 1.2 * wOil.x);
    float wO3y = weatherWave3Cos(p, fp, kO3, 1.6 * wO2.x + 1.0 * wM2x);

    // Gentle structural oil-canning + crisp sprayed-enamel orange peel (zero diagonal bands!).
    vec3 grad = kOil * (wOil.y * 0.00028 * (0.45 + 0.55 * wear))
              + kO1  * (wO1.y  * 0.00024)
              + kO2  * (wO2.y  * 0.00020)
              + kO3  * (wO3y   * 0.00014);
    e.normalPerturb = grad - n * dot(n, grad);

    // Dominant-plane 2D aperiodic multi-scale scuff & paint-chip noise (ZERO periodic dashes!).
    // Reuse fp = fwidth(p) directly instead of issuing a second fwidth(surfP).
    vec3 an = abs(n);
    bool domZ = an.z >= an.x && an.z >= an.y;
    bool domX = !domZ && an.x >= an.y;
    vec2 surfP = domZ ? p.xy : (domX ? p.yz : p.xz);
    vec2 fpSurf = domZ ? fp.xy : (domX ? fp.yz : fp.xz);
    float fp2 = max(1e-5, length(fpSurf));
    float fMacro = weatherFilter(fp2 * 6.5);
    float nMacro = fMacro > 0.025
        ? weatherNoise2(weatherRot37 * (surfP * 6.5) + vec2(3.1, -4.7)) * fMacro
        : 0.0;
    float fMicro = weatherFilter(fp2 * 26.0);
    float nMicro = fMicro > 0.025
        ? weatherNoise2(weatherRotN41 * (surfP * 26.0) + vec2(nMacro * 1.4, -nMacro * 1.1)) * fMicro
        : 0.0;

    float scuffPatch = smoothstep(0.18, 0.85, nMacro * 0.55 + nMicro * 0.45);
    float sunExpose = smoothstep(-0.12, 0.82, n.z);
    e.chalk = clamp(wear * (0.30 + 0.70 * sunExpose) * clamp(0.46 + 0.34 * mottle + 0.28 * nMacro, 0.0, 1.0), 0.0, 1.0);
    // Genuine physical matte-vs-burnished roughness variance.
    e.roughDelta = wear * (0.070 * mottle + 0.082 * scuffPatch + 0.052 * e.chalk)
                 + 0.018 * wO1.x - 0.032 * max(0.0, -nMacro);
    e.albedoMult = vec3(1.0) + wear * (vec3(0.044, 0.046, 0.052) * mottle
                                     + vec3(0.026, 0.024, 0.020) * nMacro
                                     + vec3(0.028, 0.030, 0.032) * scuffPatch);

    // True organic aperiodic paint-chip islands (zero repeating sine grid!).
    // Analytically skip high-frequency nChip when bounded chipField cannot cross smoothstep threshold.
    e.edgeChip = 0.0;
    if(needChip && wear > 0.001){
        float chipLo = 0.42 - 0.22 * wear;
        float chipBase = nMacro * 0.38 + nMicro * 0.36;
        float fChip = weatherFilter(fp2 * 64.0);
        if(chipBase + 0.26 * fChip > chipLo){
            float nChip = fChip > 0.025
                ? weatherNoise2(weatherRot67 * (surfP * 64.0) + vec2(-7.2, 5.8)) * fChip
                : 0.0;
            e.edgeChip = smoothstep(chipLo, 0.78, chipBase + nChip * 0.26) * wear;
        }
    }
    return e;
}

EnamelWeather agedEnamel(vec3 p, vec3 n, float wear){
    return agedEnamel(p, n, wear, true);
}

// ============================================================================
// 3. Satin / Brushed Anodized Metal Finish
// ============================================================================
struct AnodizedWeather {
    vec3 normalPerturb; // Fine brushed satin tangent slope
    float roughDelta;   // Micro-roughness variation + handling sheen
    float toneMult;     // Subtle oxidation & brushed tone modulation
    float cornerWrap;   // Subtle micro-bevel glint boost
};

AnodizedWeather anodizedFinish(vec3 p, vec3 n){
    AnodizedWeather a;
    vec3 fp = fwidth(p);

    const vec3 kM  = vec3( 11.4,  -8.7,  13.2);
    const vec3 kB1 = vec3( 24.0, 148.0, -132.0);
    const vec3 kB2 = vec3(-31.0, 235.0,  214.0);
    float wMx = weatherWave3Sin(p, fp, kM, 0.4);
    vec2 wB1  = weatherWave3(p, fp, kB1, 1.5 * wMx);
    vec2 wB2  = weatherWave3(p, fp, kB2, 1.3 * wB1.x - 0.7 * wMx);

    vec3 grad = kB1 * (wB1.y * 0.00012) + kB2 * (wB2.y * 0.00007);
    a.normalPerturb = grad - n * dot(n, grad);
    a.roughDelta = 0.045 * wMx + 0.026 * wB1.x + 0.015 * wB2.x;
    a.toneMult   = 1.0 + 0.058 * wMx + 0.034 * wB1.x + 0.018 * wB2.x;
    a.cornerWrap = clamp(0.68 + 0.32 * wB1.x + 0.20 * wMx, 0.25, 1.25);
    return a;
}

// ============================================================================
// 4. Molded Interior ABS / Fiberglass Pebble Trim Grain & Seam Grime
// ============================================================================
struct TrimGrain {
    vec3 normalPerturb; // Fine molded leatherette/pebble micro-normal perturbation
    float roughDelta;   // Handling polish vs matte pebble valleys
    float toneMult;     // Pebble micro-cavity + subtle handling smudge multiplier
    float grime;        // Organic smudge/seam grime modulation [0..1]
};

TrimGrain moldedTrimGrain(vec3 p, vec3 n){
    TrimGrain t;
    vec3 fp = fwidth(p);

    const vec3 kS1 = vec3(  9.5, -11.3,   8.2);
    const vec3 kS2 = vec3(-23.7,  18.4,  21.9);
    const vec3 kP1 = vec3( 215.0, -187.0,  238.0);
    const vec3 kP2 = vec3(-342.0,  298.0,  312.0);
    const vec3 kP3 = vec3( 465.0,  412.0, -488.0);

    vec2 wS1 = weatherWave3(p, fp, kS1, 1.1);
    vec2 wS2 = weatherWave3(p, fp, kS2, 1.4 * wS1.x);
    vec2 wP1 = weatherWave3(p, fp, kP1, 2.2 * wS2.x + 1.3 * wS1.x);
    vec2 wP2 = weatherWave3(p, fp, kP2, 1.7 * wP1.x - 1.1 * wS2.x);
    vec2 wP3 = weatherWave3(p, fp, kP3, 1.5 * wP2.x + 0.9 * wP1.x);

    vec3 grad = kP1 * (wP1.y * 0.00014)
              + kP2 * (wP2.y * 0.00010)
              + kP3 * (wP3.y * 0.00006);
    t.normalPerturb = grad - n * dot(n, grad);

    float pebble = wP1.x * 0.50 + wP2.x * 0.32 + wP3.x * 0.18;
    float smudge = wS1.x * 0.62 + wS2.x * 0.38;
    t.grime      = clamp(0.44 + 0.32 * smudge + 0.18 * wS2.x, 0.0, 1.0);
    t.toneMult   = 1.0 + 0.048 * pebble - 0.024 * smudge;
    t.roughDelta = -0.026 * pebble + 0.024 * smudge;
    return t;
}

// ============================================================================
// 5. Coarse Clumped Matted Glareshield Carpet / Felt + Loose Stray Micro-Threads
// ============================================================================
struct CarpetRelief {
    float height;       // Fine matted wool/felt tuft relief height [0..1]
    float crevice;      // Deep micro-crevice fibre pockets [0..1]
    float sunFade;      // Subtle sun-faded dusty lint patches [0..1]
    float hemMask;      // Organic bumpy irregular silhouette hem [0..1]
    float strayThread;  // Loose millimeter curved wool threads/lint catching grazing light [0..1]
    vec3 normalPerturb; // Coarse fibrous tuft slope for grazing sky catchlight
    float fineFibre;    // Anisotropically filtered fine fuzzy fibre grain [-1..1]
    float locks;        // Directional groups of fibres above the roots
};

// Sample a root field in a moving ray bundle through a distribution
// of upright fibres. At grazing incidence a single point on an infinitely
// thin textile would compress all the nap into transverse streaks.
vec3 feltPile(vec2 p,vec2 stepRay){
    vec3 a=weatherNoiseGrad2(p);
    vec3 b=weatherNoiseGrad2(p+stepRay)+weatherNoiseGrad2(p-stepRay);
    vec3 c=weatherNoiseGrad2(p+2.*stepRay)+weatherNoiseGrad2(p-2.*stepRay);
    return .40*a+.24*b+.06*c;
}
// The mat runs from v=0 at the seal to v=1 at the rolled edge. Project
// the cut tangent and surface Jacobian onto the plane normal to the ray.
// Their ratio gives metres across the projected cut per unit v,
// including at the grazing angles along a rolled dashboard.
float feltCoverage(vec3 p,vec2 uv,vec3 view){
    vec3 dx=dFdx(p),dy=dFdy(p);
    vec3 across=cross(dx*dFdy(uv.y)-dy*dFdx(uv.y),view);
    float scale=inversesqrt(max(dot(across,across),1.e-20));
    float distance=min(uv.y,1.-uv.y)*abs(dot(cross(dx,dy),view))*scale;
    // The tips form a loose layer over the two rigid bindings. Heights
    // vary mostly along the lift axis of the loft. A little sideways
    // splay stays visible from above.
    float height=max(.24,abs(across.z)*scale);
    float pitch=weatherNoise2(vec2(uv.x*89.,p.y*6.));
    float hair=weatherNoise2(vec2(uv.x*301.,p.y*23.))*weatherFilter(301.*fwidth(uv.x));
    float rise=distance/height+.00068*pitch+.00046*hair;
    // The aft binding compresses the loose 4 mm fringe by about 15%.
    float depth=mix(.004,.0034,clamp(uv.y,0.,1.));
    return smoothstep(-.38*depth,.62*depth,rise);
}
CarpetRelief mattedCarpetFelt(vec3 p, vec2 uv,vec3 n,vec3 view){
    CarpetRelief c;
    vec2 xy = p.xy;
    vec2 fp2 = max(vec2(1e-5), fwidth(xy));
    float fpIso = min(fp2.x, fp2.y) * 0.72 + max(fp2.x, fp2.y) * 0.28;

    // Group fibres into tufts at a 3 mm pitch across the dashboard.
    const float tuftRate=330., tuftWeight=.80, heightScale=.52;
    vec2 slope=(view/max(.14,abs(dot(n,view)))-n).xy;
    float fClump = weatherFilter(fpIso * tuftRate);
    float fNap   = weatherFilter(fpIso * 750.0);
    float fFuzz  = weatherFilter(fpIso * 1240.0);

    float broad = weatherNoise2(xy * 18.0 + vec2(3.7, -5.2));
    vec2 q = xy + vec2(broad, -broad) * 0.0008;

    vec2 stepRay=weatherRot37*(slope*(.00079*tuftRate));
    vec3 clump=feltPile(weatherRot37*(q*tuftRate),stepRay);
    float nap  = weatherNoise2(weatherRotN41 * (q * vec2(665.0, 815.0)) + vec2(17.3, -8.4));
    float fuzz = weatherNoise2(weatherRot67 * (xy * 1180.0)) * fFuzz;
    // Fine locks combed along the deck. Measure the footprint in
    // 1.2 by 11 mm cells so the narrower pitch can still resolve.
    vec2 weave=mat2(.989,.148,-.148,.989)*q*vec2(835.,91.);
    vec2 dx=dFdx(weave),dy=dFdy(weave);
    c.locks=weatherNoise2(weave)*inversesqrt(1.+2.6*(dot(dx,dx)+dot(dy,dy)));

    float pileRaw = clump.x * tuftWeight * fClump + nap * .32 * fNap + fuzz * .06;
    float height  = clamp(0.54 + heightScale * pileRaw, 0.0, 1.0);
    float crevice = smoothstep(-0.56, 0.44, pileRaw * 1.18 + 0.08 * broad);
    crevice = mix(0.68, crevice, clamp(fClump * 0.65 + fNap * 0.45, 0.0, 1.0));

    float fadeBroad = clamp(0.5 + 0.5 * broad, 0.0, 1.0);
    float lintTips  = smoothstep(0.40, 0.92, fuzz * 0.5 + 0.5) * fFuzz * crevice;

    // Sparse loose curved millimeter stray wool threads & raised carpet loops.
    float thread = 0.0;
    vec2 tp = weatherRot37 * (xy * 116.0);
    vec3 tRnd = weatherHash23(floor(tp) * 2.41 + 9.3);
    if(tRnd.z > 0.55){
        vec2 tDir = tRnd.xy - 0.5 + vec2(1e-4, 0.0);
        vec2 tT = tDir * inversesqrt(dot(tDir, tDir));
        vec2 tN = vec2(-tT.y, tT.x);
        vec2 tRel = fract(tp) - (vec2(0.5) + (tRnd.yz - 0.5) * 0.26);
        float along = dot(tRel, tT);
        float perp = dot(tRel, tN) - (tRnd.x - 0.5) * 0.85 * along * along;
        float wPhys = .020 + .015*tRnd.x;
        float wEff = max(wPhys, fpIso * 116.0 * 0.9);
        if(abs(perp) < wEff * 1.4){
            float lenFade = 1.0 - smoothstep(0.14, 0.34, abs(along));
            // The outermost loop is exposed over its own shadow.
            float crest=smoothstep(.72,.97,tRnd.z);
            thread=(1.-smoothstep(0.,wEff*1.4,abs(perp)))*(wPhys/wEff)*lenFade*(.32+crest);
        }
    }

    float hemMask=feltCoverage(p,uv,view);

    // Project the negative height gradient into the local tangent plane.
    // .58 mm of coherent tuft relief in a 3.16 mm deep pile.
    float lift=.00058*heightScale*tuftWeight*tuftRate*fClump;
    vec3 grad=vec3(transpose(weatherRot37)*clump.yz*lift,0.);

    c.height        = height;
    c.crevice       = clamp(crevice, 0.24, 1.0);
    c.sunFade       = clamp(fadeBroad * 0.42 + lintTips * 0.58, 0.0, 1.0);
    c.hemMask       = hemMask;
    c.strayThread   = thread;
    c.normalPerturb = n*dot(n,grad)-grad;
    c.fineFibre     = fuzz;
    return c;
}

#endif
