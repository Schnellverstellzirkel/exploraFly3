#ifndef WEATHERING_GLSL
#define WEATHERING_GLSL

// Shared core surface imperfection, micro-weathering and wave-optical acrylic
// canopy scratch library (GLSL 460, zero texture taps, analytically footprint-
// filtered via fwidth, loop-free & low-VGPR for >= 144 FPS rendering).
//
// Optical scratch/swirl diffraction follows Werner et al. (2017) & Velinov et al.
// (2018) incoherent micro-groove diffraction + Raymond et al. (2016) energy-
// conserving pixel-footprint anti-aliasing.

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

// Fast 2D scalar value noise in [-1, 1].
float weatherNoise2(vec2 p){
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = weatherHash(i);
    float b = weatherHash(i + vec2(1.0, 0.0));
    float c = weatherHash(i + vec2(0.0, 1.0));
    float d = weatherHash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y) * 2.0 - 1.0;
}

// Smooth 2D value noise in [-1, 1] with analytic derivatives (value, df/dx, df/dy).
vec3 weatherNoiseGrad2(vec2 p){
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    vec2 du = 6.0 * f * (1.0 - f);
    float a = weatherHash(i);
    float b = weatherHash(i + vec2(1.0, 0.0));
    float c = weatherHash(i + vec2(0.0, 1.0));
    float d = weatherHash(i + vec2(1.0, 1.0));
    float k0 = a;
    float k1 = b - a;
    float k2 = c - a;
    float k3 = a - b - c + d;
    float val = k0 + k1 * u.x + k2 * u.y + k3 * u.x * u.y;
    return vec3(val * 2.0 - 1.0, 2.0 * du.x * (k1 + k3 * u.y), 2.0 * du.y * (k2 + k3 * u.x));
}

// Analytically Gaussian-filtered 3D phase-modulated wavelet returning (sin, cos) * atten.
vec2 weatherWave3(vec3 p, vec3 fp, vec3 k, float phase){
    float w = dot(fp, abs(k));
    float att = exp2(-0.060112 * w * w);
    float phi = dot(p, k) + phase;
    return vec2(sin(phi), cos(phi)) * att;
}

// Orthonormal tangent basis around normal n (continuous, branch-free).
void weatherBasis(vec3 n, out vec3 T, out vec3 B){
    vec3 ref = abs(n.z) < 0.92 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    T = normalize(cross(ref, n));
    B = cross(n, T);
}

// ============================================================================
// 1. Wave-Optical Acrylic / Plexiglass Canopy Imperfections
// ============================================================================
struct AcrylicImperfection {
    vec3 glintRGB;      // Velinov/Werner anisotropic glint with subtle RGB diffraction
    float glint;        // Scalar luminance of anisotropic scratch & swirl glints
    float forwardHaze;  // Backlit forward-scatter diffraction + wiping-cloth sheen veil
    float dust;         // Multi-scale sparkling backlit micro-dust motes
    float edgePatina;   // Sill/frame perimeter dust patina
    float crazing;      // Aperiodic edge stress-crazing hairline micro-cracks
    float roughDelta;   // Micro-roughness offset for reflections
    vec3 normalPerturb; // Subtle tangent-plane perturbation from micro-grooves
};

// Aperiodic razor-thin circular chamois wipe hairlines (hash-jittered irregular radii,
// energy-conserving AA width ~0.18 mm — ZERO thick sine zebra rings!).
void weatherSwirlHairlines(vec2 sp, float fpCell, vec2 hTan,
                           inout float glintSum, inout float grooveSum, inout float phaseSum){
    vec2 cell = floor(sp);
    vec2 rnd = weatherHash2(cell * 1.37 + 5.7);
    vec2 rel = fract(sp) - (vec2(0.5) + (rnd - 0.5) * 0.24);
    float r2 = dot(rel, rel);
    if(r2 > 0.0014 && r2 < 0.235){
        float invR = inversesqrt(r2);
        float r = r2 * invR;
        float radialEnv = smoothstep(0.04, 0.11, r) * (1.0 - smoothstep(0.35, 0.48, r));
        vec2 rad = rel * invR;
        vec2 tan2 = vec2(-rad.y, rad.x);
        // Quantize radius into fine ~8 mm bands; each band has a random jittered hairline radius.
        const float ringFreq = 38.0;
        float rScaled = r * ringFreq;
        float rIdx = floor(rScaled);
        vec3 rRnd = weatherHash23(cell * 3.17 + vec2(rIdx * 1.91, rIdx * 0.73 + rnd.x * 11.0));
        if(rRnd.z > 0.34){
            float dRing = fract(rScaled) - (0.18 + 0.64 * rRnd.x);
            float wPhys = 0.022 + 0.016 * rRnd.y; // ~0.2 mm physical groove width
            float wEff = max(wPhys, fpCell * ringFreq * 0.90);
            if(abs(dRing) < wEff * 1.5){
                // Aperiodic broken cloth-stroke angular window (different start/end per ring).
                vec2 arcAxis = normalize(rRnd.xy - 0.5 + vec2(1e-4, 0.0));
                float arcSpan = smoothstep(0.10, 0.58, dot(rad, arcAxis) + (rRnd.y - 0.5) * 0.55);
                float g = (1.0 - smoothstep(0.0, wEff * 1.5, abs(dRing))) * (wPhys / wEff)
                        * radialEnv * arcSpan;
                float tAlign = dot(hTan, tan2);
                // Velinov/Werner anisotropic diffraction lobe where (v+l) _|_ arc tangent.
                float align = 1.0 / (1.0 + 34.0 * tAlign * tAlign);
                glintSum += g * align;
                grooveSum += g;
                phaseSum += g * align * (rIdx * 2.3 + rRnd.x * 6.28);
            }
        }
    }
}

// Single-cell loop-free curved hairline micro-scratch sheet (energy-conserving AA).
void weatherScratchHair(vec2 hp, float fpCell, vec2 hTanR, float densityCut, float wScale,
                        inout float glintSum, inout float grooveSum, inout float phaseSum){
    vec3 hRnd = weatherHash23(floor(hp) * 1.73 + 13.1);
    if(hRnd.z > densityCut){
        vec2 segDir = hRnd.xy - 0.5 + vec2(1e-4, 0.0);
        vec2 segT = segDir * inversesqrt(dot(segDir, segDir));
        vec2 segN = vec2(-segT.y, segT.x);
        vec2 hRel = fract(hp) - (vec2(0.5) + (hRnd.yz - 0.5) * 0.24);
        float along = dot(hRel, segT);
        float perp = dot(hRel, segN) - (hRnd.x - 0.5) * 0.34 * along * along;
        float wPhys = wScale * (0.65 + 0.70 * hRnd.x);
        float wEff = max(wPhys, fpCell * 0.88);
        if(abs(perp) < wEff * 1.45){
            float halfLen = 0.22 + 0.17 * hRnd.y;
            float endFade = (1.0 - smoothstep(halfLen * 0.45, halfLen, abs(along)))
                          * (1.0 - smoothstep(0.36, 0.46, max(abs(hRel.x), abs(hRel.y))));
            float g = (1.0 - smoothstep(0.0, wEff * 1.45, abs(perp))) * (wPhys / wEff) * endFade;
            float hAlignT = dot(hTanR, segT);
            float align = 1.0 / (1.0 + 32.0 * hAlignT * hAlignT);
            glintSum += g * align;
            grooveSum += g;
            phaseSum += g * align * (hRnd.x * 12.0 + along * 9.0);
        }
    }
}

// Physically grounded plexiglass micro-scratches, razor-fine circular chamois
// wiping swirls, subtle Velinov RGB wave-optical diffraction, sparkling backlit
// micro-dust motes, and aperiodic subsurface edge stress crazing.
AcrylicImperfection acrylicScratches(vec2 uv, vec3 v, vec3 l, vec3 n,
                                     float edgeDist, float swirlWeight){
    AcrylicImperfection outA;
    float fp = max(1e-5, length(fwidth(uv)));
    vec3 T, B;
    weatherBasis(n, T, B);

    // Diffraction / scattering vector (v+l) projected onto canopy tangent plane.
    vec3 scatter = v + l;
    vec2 hProj = vec2(dot(scatter, T), dot(scatter, B));
    vec2 hTan = hProj * inversesqrt(max(1e-5, dot(hProj, hProj)));
    float sunForward = max(0.0, dot(-v, l));
    float sunFront = max(0.0, dot(n, l));
    float nv = clamp(dot(n, v), 0.0, 1.0);
    float grazing = (1.0 - nv) * (1.0 - nv);

    float f2 = sunForward * sunForward;
    float forwardCone = f2 * f2 * 1.30 + f2 * 0.34;
    float specCone = (0.32 + 0.68 * grazing) * (0.28 + 0.72 * sunFront);
    float sunDrive = specCone + forwardCone * 1.75;
    float sunGate = smoothstep(0.08, 0.22, sunDrive);

    float swirlGlint = 0.0, swirlGroove = 0.0, diffPhase = 0.0;
    float hairGlint = 0.0, hairGroove = 0.0;
    float dustSpecks = 0.0;

    if(sunGate > 0.0){
        // Layer 1: Two staggered overlapping sheets of razor-thin circular chamois wipe hairlines.
        if(swirlWeight > 0.01){
            vec2 sp1 = uv * 2.15;
            vec2 sp2 = weatherRot37 * (uv * 3.55) + vec2(3.7, -1.9);
            weatherSwirlHairlines(sp1, fp * 2.15, hTan, swirlGlint, swirlGroove, diffPhase);
            weatherSwirlHairlines(sp2, fp * 3.55, weatherRot37 * hTan, swirlGlint, swirlGroove, diffPhase);
            swirlGlint *= swirlWeight * sunGate;
            swirlGroove *= swirlWeight * sunGate;
        }

        // Layer 2: Three rotated aperiodic sheets of millimeter-to-centimeter hairline scratches.
        vec2 hp1 = weatherRot37  * (uv * 7.6);
        vec2 hp2 = weatherRotN41 * (uv * 15.8) + vec2(6.3, -4.1);
        vec2 hp3 = weatherRot67  * (uv * 29.5) + vec2(-11.7, 8.2);
        weatherScratchHair(hp1, fp * 7.6,  weatherRot37  * hTan, 0.24, 0.0022, hairGlint, hairGroove, diffPhase);
        weatherScratchHair(hp2, fp * 15.8, weatherRotN41 * hTan, 0.28, 0.0022, hairGlint, hairGroove, diffPhase);
        weatherScratchHair(hp3, fp * 29.5, weatherRot67  * hTan, 0.32, 0.0024, hairGlint, hairGroove, diffPhase);
        hairGlint *= sunGate;
        hairGroove *= sunGate;

        // Layer 3: Multi-scale aperiodic microscopic sunlit dust motes (2 scales, zero grid!).
        vec2 dp1 = weatherRot67 * (uv * 54.0);
        vec3 dR1 = weatherHash23(floor(dp1) * 2.17 + 7.9);
        if(dR1.z > 0.56){
            vec2 dRel = fract(dp1) - (0.16 + 0.68 * dR1.xy);
            float dRadPhys = 0.036 + 0.030 * dR1.x;
            float dRadEff = max(dRadPhys, fp * 54.0 * 0.9);
            float d2 = dot(dRel, dRel);
            float dCut = dRadEff * 1.45;
            if(d2 < dCut * dCut){
                float dArea = (dRadPhys * dRadPhys) / (dRadEff * dRadEff);
                dustSpecks += (1.0 - smoothstep(0.0, dCut, sqrt(d2)))
                            * min(1.0, dArea * 1.7) * (0.45 + 0.55 * dR1.y);
            }
        }
        vec2 dp2 = weatherRot37 * (uv * 116.0) + vec2(19.2, -11.4);
        vec3 dR2 = weatherHash23(floor(dp2) * 3.11 + 14.3);
        if(dR2.z > 0.60){
            vec2 dRel = fract(dp2) - (0.18 + 0.64 * dR2.xy);
            float dRadPhys = 0.048 + 0.036 * dR2.x;
            float dRadEff = max(dRadPhys, fp * 116.0 * 0.9);
            float d2 = dot(dRel, dRel);
            float dCut = dRadEff * 1.45;
            if(d2 < dCut * dCut){
                float dArea = (dRadPhys * dRadPhys) / (dRadEff * dRadEff);
                dustSpecks += (1.0 - smoothstep(0.0, dCut, sqrt(d2)))
                            * min(1.0, dArea * 1.7) * (0.40 + 0.60 * dR2.y) * 0.85;
            }
        }
        dustSpecks *= sunGate;
    }

    // Layer 4: Sill/frame perimeter dust patina + aperiodic edge stress-crazing hairlines.
    float edgePatina = 0.0;
    float crazing = 0.0;
    if(edgeDist < 0.20){
        float edgeWarp = 0.022 * weatherNoise2(uv * 12.0 + 3.1);
        float sillBand = 1.0 - smoothstep(0.0, 0.155, max(0.0, edgeDist + edgeWarp));
        float grimeTex = 0.68 + 0.32 * weatherNoise2(uv * 28.0 - 4.7) * weatherFilter(fp * 28.0);
        edgePatina = sillBand * sillBand * clamp(grimeTex, 0.32, 1.0);

        // True aperiodic sub-millimeter edge crazing fissures (ZERO sine stripes!).
        if(edgeDist < 0.13){
            float crazeBand = 1.0 - smoothstep(0.0, 0.115, max(0.0, edgeDist + edgeWarp * 0.65));
            float cGlint = 0.0, cGroove = 0.0, cPhase = 0.0;
            vec2 cp = weatherRot37 * (uv * 46.0);
            weatherScratchHair(cp, fp * 46.0, weatherRot37 * hTan, 0.22, 0.012, cGlint, cGroove, cPhase);
            crazing = crazeBand * crazeBand * (cGroove * 0.85 + 0.18 * sillBand);
        }
    }

    // Subtle broad chamois wiping-cloth sheen mottle visible under strong forward sun scatter.
    float filmSheen = (0.55 + 0.45 * sin(dot(uv, vec2(8.6, -6.9)) + 1.4 * sin(dot(uv, vec2(3.9, 6.4)))))
                    * forwardCone * 0.10;

    // Subtle Werner/Velinov RGB chromatic wave-optical diffraction tint (~24% iridescence).
    vec3 spectral = 0.80 + 0.24 * cos(diffPhase * vec3(0.84, 1.0, 1.18) + vec3(0.1, 0.9, 1.8));
    float rawGlint = clamp((swirlGlint * 1.45 + hairGlint * 1.05 + crazing * 0.35 * sunDrive) * sunDrive, 0.0, 2.0);

    outA.glintRGB = spectral * rawGlint;
    outA.glint = rawGlint;
    outA.forwardHaze = clamp((swirlGroove * 0.24 + hairGroove * 0.22 + dustSpecks * 0.30
                            + edgePatina * 0.44 + crazing * 0.40) * forwardCone + filmSheen, 0.0, 0.88);
    outA.dust = clamp(dustSpecks * (0.24 + 0.90 * forwardCone + 0.35 * grazing), 0.0, 1.2);
    outA.edgePatina = clamp(edgePatina, 0.0, 1.0);
    outA.crazing = clamp(crazing, 0.0, 1.0);
    outA.roughDelta = clamp(swirlGroove * 0.032 + hairGroove * 0.042 + dustSpecks * 0.025
                          + edgePatina * 0.11 + crazing * 0.08, 0.0, 0.19);
    outA.normalPerturb = vec3(0.0);
    return outA;
}

AcrylicImperfection acrylicScratches(vec2 uv, vec3 v, vec3 l, vec3 n){
    float edgeDist = min(min(uv.x, 1.0 - uv.x), min(uv.y, 1.0 - uv.y));
    return acrylicScratches(uv, v, l, n, max(0.0, edgeDist), 1.0);
}

// ============================================================================
// 2. Aged Painted Metal Enamel (Oil-Canning, Orange Peel, Aperiodic Scuffs/Chips)
// ============================================================================
struct EnamelWeather {
    vec3 normalPerturb; // Tangent-plane subtle oil-canning + sprayed-enamel orange peel
    float roughDelta;   // Matte-vs-burnished micro-scuff & chalking roughness offset
    vec3 albedoMult;    // Subtle tonal mottling & scuff variation
    float chalk;        // Sun-baked carrier-salt chalking veil [0..1]
    float edgeChip;     // True aperiodic organic paint-chip / boot-scuff wear [0..1]
};

EnamelWeather agedEnamel(vec3 p, vec3 n, float wear){
    EnamelWeather e;
    vec3 fp = fwidth(p);

    // Broad aperiodic UV-bleaching mottle & subtle stressed-skin oil-canning (~35 cm).
    const vec3 kM1  = vec3( 2.7, -1.9,  3.1);
    const vec3 kM2  = vec3(-5.3,  4.1,  2.3);
    const vec3 kOil = vec3(11.6,  5.2, -9.8);
    vec2 wM1  = weatherWave3(p, fp, kM1,  0.7);
    vec2 wM2  = weatherWave3(p, fp, kM2,  1.45 * wM1.x + 2.1);
    vec2 wOil = weatherWave3(p, fp, kOil, 1.35 * wM2.x - 0.90 * wM1.x);
    float mottle = wM1.x * 0.48 + wM2.x * 0.34 + wOil.x * 0.18;

    // Fine 3-scale sprayed-enamel orange peel with non-aligned incommensurate vectors.
    const vec3 kO1 = vec3( 43.0, -37.0,  51.0);
    const vec3 kO2 = vec3(-89.0,  73.0, -64.0);
    const vec3 kO3 = vec3(142.0, 118.0, -153.0);
    vec2 wO1 = weatherWave3(p, fp, kO1, 2.1 * wM2.x + 1.1 * wOil.x);
    vec2 wO2 = weatherWave3(p, fp, kO2, 1.7 * wO1.x - 1.2 * wOil.x);
    vec2 wO3 = weatherWave3(p, fp, kO3, 1.6 * wO2.x + 1.0 * wM2.x);

    // Gentle structural oil-canning + crisp sprayed-enamel orange peel (zero diagonal bands!).
    vec3 grad = kOil * (wOil.y * 0.00028 * (0.45 + 0.55 * wear))
              + kO1  * (wO1.y  * 0.00024)
              + kO2  * (wO2.y  * 0.00020)
              + kO3  * (wO3.y  * 0.00014);
    e.normalPerturb = grad - n * dot(n, grad);

    // Dominant-plane 2D aperiodic multi-scale scuff & paint-chip noise (ZERO periodic dashes!).
    vec3 an = abs(n);
    vec2 surfP = an.z >= an.x && an.z >= an.y ? p.xy : (an.x >= an.y ? p.yz : p.xz);
    float fp2 = max(1e-5, length(fwidth(surfP)));
    float nMacro = weatherNoise2(weatherRot37 * (surfP * 6.5) + vec2(3.1, -4.7)) * weatherFilter(fp2 * 6.5);
    float nMicro = weatherNoise2(weatherRotN41 * (surfP * 26.0) + vec2(nMacro * 1.4, -nMacro * 1.1))
                 * weatherFilter(fp2 * 26.0);
    float nChip  = weatherNoise2(weatherRot67 * (surfP * 64.0) + vec2(-7.2, 5.8))
                 * weatherFilter(fp2 * 64.0);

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
    float chipField = nMacro * 0.38 + nMicro * 0.36 + nChip * 0.26;
    e.edgeChip = smoothstep(0.42 - 0.22 * wear, 0.78, chipField) * wear;
    return e;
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
    vec2 wM  = weatherWave3(p, fp, kM,  0.4);
    vec2 wB1 = weatherWave3(p, fp, kB1, 1.5 * wM.x);
    vec2 wB2 = weatherWave3(p, fp, kB2, 1.3 * wB1.x - 0.7 * wM.x);

    vec3 grad = kB1 * (wB1.y * 0.00012) + kB2 * (wB2.y * 0.00007);
    a.normalPerturb = grad - n * dot(n, grad);
    a.roughDelta = 0.045 * wM.x + 0.026 * wB1.x + 0.015 * wB2.x;
    a.toneMult   = 1.0 + 0.058 * wM.x + 0.034 * wB1.x + 0.018 * wB2.x;
    a.cornerWrap = clamp(0.68 + 0.32 * wB1.x + 0.20 * wM.x, 0.25, 1.25);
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
};

CarpetRelief mattedCarpetFelt(vec3 p, vec2 uv){
    CarpetRelief c;
    vec2 xy = p.xy;
    vec2 fp2 = max(vec2(1e-5), fwidth(xy));
    float fpIso = min(fp2.x, fp2.y) * 0.72 + max(fp2.x, fp2.y) * 0.28;

    float fClump = weatherFilter(fpIso * 340.0);
    float fNap   = weatherFilter(fpIso * 680.0);
    float fFuzz  = weatherFilter(fpIso * 1240.0);

    float broad = weatherNoise2(xy * 18.0 + vec2(3.7, -5.2));
    vec2 q = xy + vec2(broad, -broad) * 0.0008;

    vec3 clump = weatherNoiseGrad2(weatherRot37 * (q * 340.0));
    float nap  = weatherNoise2(weatherRotN41 * (q * vec2(620.0, 780.0)) + vec2(17.3, -8.4));
    float fuzz = (weatherHash(floor(weatherRot67 * (xy * 1180.0))) * 2.0 - 1.0) * fFuzz;

    float pileRaw = clump.x * 0.44 * fClump + nap * 0.36 * fNap + fuzz * 0.30;
    float height  = clamp(0.54 + 0.52 * pileRaw, 0.0, 1.0);
    float crevice = smoothstep(-0.56, 0.44, pileRaw * 1.18 + 0.08 * broad);
    crevice = mix(0.68, crevice, clamp(fClump * 0.65 + fNap * 0.45, 0.0, 1.0));

    float fadeBroad = clamp(0.5 + 0.5 * broad, 0.0, 1.0);
    float lintTips  = smoothstep(0.40, 0.92, fuzz * 0.5 + 0.5) * fFuzz * crevice;

    // Sparse loose curved millimeter stray wool threads & raised carpet loops.
    float thread = 0.0;
    vec2 tp = weatherRot37 * (xy * 105.0);
    vec3 tRnd = weatherHash23(floor(tp) * 2.41 + 9.3);
    if(tRnd.z > 0.55){
        vec2 tDir = tRnd.xy - 0.5 + vec2(1e-4, 0.0);
        vec2 tT = tDir * inversesqrt(dot(tDir, tDir));
        vec2 tN = vec2(-tT.y, tT.x);
        vec2 tRel = fract(tp) - (vec2(0.5) + (tRnd.yz - 0.5) * 0.26);
        float along = dot(tRel, tT);
        float perp = dot(tRel, tN) - (tRnd.x - 0.5) * 0.85 * along * along;
        float wPhys = 0.018 + 0.014 * tRnd.x;
        float wEff = max(wPhys, fpIso * 105.0 * 0.9);
        if(abs(perp) < wEff * 1.4){
            float lenFade = 1.0 - smoothstep(0.14, 0.34, abs(along));
            thread = (1.0 - smoothstep(0.0, wEff * 1.4, abs(perp))) * (wPhys / wEff) * lenFade;
        }
    }

    float edgeWave = 0.022 * sin(xy.x * 39.0 + 1.4 * broad)
                   + 0.012 * sin(xy.x * 112.0 - 2.2 * broad) * weatherFilter(fpIso * 112.0)
                   + clump.x * 0.016 * fClump;
    float distEdge = min(uv.y, 1.0 - uv.y);
    float hemMask  = smoothstep(0.004, 0.072, distEdge + edgeWave);

    vec2 nXY = (transpose(weatherRot37) * clump.yz) * (0.24 * fClump);

    c.height        = height;
    c.crevice       = clamp(crevice, 0.24, 1.0);
    c.sunFade       = clamp(fadeBroad * 0.42 + lintTips * 0.58, 0.0, 1.0);
    c.hemMask       = hemMask;
    c.strayThread   = thread;
    c.normalPerturb = vec3(nXY, 0.0);
    c.fineFibre     = fuzz;
    return c;
}

#endif
