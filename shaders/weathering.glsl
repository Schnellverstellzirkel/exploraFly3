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

// Single-cell loop-free curved hairline micro-scratch sheet (energy-conserving AA).
// Orientation is anchored around `baseAngle` with half-spread `angleSpread` so
// high-speed canopy scratches follow the real aerodynamic slipstream (+v / localPos.y)
// rather than chaotic random ruler slashes.
void weatherScratchHair(vec2 hp, float fpCell, vec2 hTanR, float densityCut, float wScale,
                        float curveAmt, float lobeSharp, float baseAngle, float angleSpread,
                        inout float glintSum, inout float grooveSum, inout float phaseSum){
    vec3 hRnd = weatherHash23(floor(hp) * 1.73 + 13.1);
    if(hRnd.z > densityCut){
        vec2 hRel = fract(hp) - (vec2(0.5) + (hRnd.yz - 0.5) * 0.28);
        float maxRel = max(abs(hRel.x), abs(hRel.y));
        if(maxRel < 0.46){
            float ang = baseAngle + (hRnd.x - 0.5) * 2.0 * angleSpread;
            vec2 segT = vec2(cos(ang), sin(ang));
            vec2 segN = vec2(-segT.y, segT.x);
            float along = dot(hRel, segT);
            float perp = dot(hRel, segN) - (hRnd.y - 0.5) * curveAmt * along * along;
            float wPhys = wScale * (0.55 + 0.85 * fract(hRnd.x * 17.3));
            float wEff = max(wPhys, fpCell * 0.92);
            if(abs(perp) < wEff * 1.45){
                float halfLen = 0.20 + 0.16 * fract(hRnd.y * 13.7);
                if(abs(along) < halfLen){
                    float endFade = (1.0 - smoothstep(halfLen * 0.30, halfLen, abs(along)))
                                  * (1.0 - smoothstep(0.34, 0.46, maxRel));
                    float g = (1.0 - smoothstep(0.0, wEff * 1.45, abs(perp))) * (wPhys / wEff) * endFade;
                    float hAlignT = dot(hTanR, segT);
                    // Tight Werner/Velinov anisotropic micro-groove diffraction lobe (q_parallel _|_ tangent).
                    float align = 1.0 / (1.0 + lobeSharp * hAlignT * hAlignT);
                    glintSum += g * align;
                    grooveSum += g;
                    phaseSum += g * align * (hRnd.x * 14.0 + along * 8.0);
                }
            }
        }
    }
}

// SFU-free specialization for aerodynamic slipstream micro-sleeks clustered
// tightly around +v (baseAngle = pi/2, |delta| <= 0.26 rad; < 2e-4 rad error).
void weatherScratchHairAero(vec2 hp, float fpCell, vec2 hTanR, float densityCut, float wScale,
                            float curveAmt, float lobeSharp, float angleSpread,
                            inout float glintSum, inout float grooveSum, inout float phaseSum){
    vec3 hRnd = weatherHash23(floor(hp) * 1.73 + 13.1);
    if(hRnd.z > densityCut){
        vec2 hRel = fract(hp) - (vec2(0.5) + (hRnd.yz - 0.5) * 0.28);
        float maxRel = max(abs(hRel.x), abs(hRel.y));
        if(maxRel < 0.46){
            float delta = (hRnd.x - 0.5) * (2.0 * angleSpread);
            float d2 = delta * delta;
            vec2 segT = vec2(-delta * (1.0 - d2 * 0.16666667), 1.0 - 0.5 * d2);
            vec2 segN = vec2(-segT.y, segT.x);
            float along = dot(hRel, segT);
            float perp = dot(hRel, segN) - (hRnd.y - 0.5) * curveAmt * along * along;
            float wPhys = wScale * (0.55 + 0.85 * fract(hRnd.x * 17.3));
            float wEff = max(wPhys, fpCell * 0.92);
            if(abs(perp) < wEff * 1.45){
                float halfLen = 0.20 + 0.16 * fract(hRnd.y * 13.7);
                if(abs(along) < halfLen){
                    float endFade = (1.0 - smoothstep(halfLen * 0.30, halfLen, abs(along)))
                                  * (1.0 - smoothstep(0.34, 0.46, maxRel));
                    float g = (1.0 - smoothstep(0.0, wEff * 1.45, abs(perp))) * (wPhys / wEff) * endFade;
                    float hAlignT = dot(hTanR, segT);
                    float align = 1.0 / (1.0 + lobeSharp * hAlignT * hAlignT);
                    glintSum += g * align;
                    grooveSum += g;
                    phaseSum += g * align * (hRnd.x * 14.0 + along * 8.0);
                }
            }
        }
    }
}

// Physically grounded plexiglass micro-scratches: aerodynamic slipstream micro-sleeks
// along +v (airflow direction), short subtle chamois maintenance hairlines, Cornette-Shanks
// Perspex forward micro-haze around the sun, microscopic sunlit dust motes, and subtle
// 1-cm rubber-gasket edge crazing (zero white frosting or frame bleed).
AcrylicImperfection acrylicScratches(vec2 uv, vec3 v, vec3 l, vec3 n, vec3 T, vec3 B,
                                     float edgeDist, float swirlWeight, float sunWeight){
    AcrylicImperfection outA;
    float fp = max(1e-5, length(fwidth(uv)));

    // Fade scratches cleanly right before the frame gasket so nothing blooms over dark columns/rails.
    float clearFrame = smoothstep(0.008, 0.045, edgeDist);

    float hairGlint = 0.0, hairGroove = 0.0, diffPhase = 0.0;
    float dustSpecks = 0.0;
    float forwardCone = 0.0, grazing = 0.0, sunDrive = 0.0, mieVeil = 0.0;
    vec2 hTan = vec2(1.0, 0.0);
    bool haveHTan = false;

    if(sunWeight > 0.002){
        float mu = clamp(dot(-v, l), -1.0, 1.0);
        float sunForward = max(0.0, mu);
        // Thin two-sided transmissive sheet receives sunlight on whichever face points sunward.
        float sunIncidence = abs(dot(n, l));
        float nv = clamp(abs(dot(n, v)), 0.0, 1.0);
        grazing = (1.0 - nv) * (1.0 - nv);

        float f2 = sunForward * sunForward;
        float f4 = f2 * f2;
        float f8 = f4 * f4;
        float f16 = f8 * f8;
        // Forward transmission diffraction peaks sharply in a realistic ~2-32 deg cone around the sun.
        forwardCone = f4 * 0.45 + f8 * 1.35 + f16 * 2.20;
        // Away from the sun, micro-scratches stay whisper-faint (never bright white lines in blue sky).
        float specCone = (0.012 + 0.055 * grazing) * (0.25 + 0.75 * sunIncidence);
        sunDrive = specCone + forwardCone * (0.55 + 0.55 * swirlWeight);
        float sunGate = smoothstep(0.015, 0.10, sunDrive);
        float gateFrame = sunGate * clearFrame;

        // Resolution-adaptive analytical bound on peak possible micro-scratch glint
        // (accounting for Raymond et al. 2016 wPhys/wEff pixel-footprint energy conservation).
        // Skip hair evaluation only when even a 100%-aligned scratch adds < 0.25/255.
        float maxHairGlint = sunDrive * gateFrame * min(1.0, 0.0015 / max(1e-5, fp * 22.0));
        if(maxHairGlint > 0.0022){
            // Wave-optical momentum-transfer vector q = v + l projected onto the UV-aligned
            // canopy tangent plane (T along +u cross-flow, B along +v airflow).
            vec3 scatter = v + l;
            vec2 hProj = vec2(dot(scatter, T), dot(scatter, B));
            float hLen2 = dot(hProj, hProj);
            hTan = hLen2 > 1e-6 ? hProj * inversesqrt(hLen2) : vec2(1.0, 0.0);
            haveHTan = true;

            // Primary families (75%): Aerodynamic slipstream micro-sleeks aligned along +v (pi/2 +/- 11 deg).
            // Stretched slightly in v (uv * vec2(cross, along)) for authentic slender 2-6 cm airflow streaks.
            vec2 ap1 = vec2(uv.x * 26.0, uv.y * 13.5) + vec2( 2.1, -4.7);
            vec2 ap2 = vec2(uv.x * 48.0, uv.y * 24.0) + vec2(-9.3,  6.1);
            // Scale hTan by cell aspect ratio so diffraction alignment stays physically exact in metric space!
            vec2 hTanAero = normalize(vec2(hTan.x * 2.0, hTan.y) + vec2(1e-5, 0.0));
            weatherScratchHairAero(ap1, fp * 22.0, hTanAero, 0.34, 0.00068, 0.14, 78.0, 0.18, hairGlint, hairGroove, diffPhase);
            weatherScratchHairAero(ap2, fp * 40.0, hTanAero, 0.30, 0.00090, 0.16, 66.0, 0.22, hairGlint, hairGroove, diffPhase);
            if(maxHairGlint > 0.0055){
                vec2 ap3 = vec2(uv.x * 84.0, uv.y * 42.0) + vec2(14.7, 11.2);
                weatherScratchHairAero(ap3, fp * 68.0, hTanAero, 0.34, 0.00125, 0.18, 52.0, 0.26, hairGlint, hairGroove, diffPhase);
            }

            // Secondary families (25%): Short 1.5-3.5 cm fore-and-aft chamois wipe sleeks (gentle +/- 32 deg curve)
            // plus ultra-fine short random handling micro-hairlines (ZERO 20-cm ruler slashes!).
            if(swirlWeight > 0.05 && maxHairGlint > 0.0045){
                const float halfPi = 1.5707963;
                vec2 wp1 = weatherRot37  * (uv * 22.0) + vec2( 5.3, -2.9);
                vec2 wp2 = weatherRotN41 * (uv * 38.0) + vec2(-8.1,  9.4);
                weatherScratchHair(wp1, fp * 22.0, weatherRot37  * hTan, 0.42, 0.00085, 0.48, 82.0, halfPi - 0.64, 0.55, hairGlint, hairGroove, diffPhase);
                weatherScratchHair(wp2, fp * 38.0, weatherRotN41 * hTan, 0.46, 0.00110, 0.42, 70.0, 0.0, 3.14159, hairGlint, hairGroove, diffPhase);
            }
            hairGlint *= gateFrame;
            hairGroove *= gateFrame;

            // Microscopic backlit dust motes (pinpoint ~0.25-0.6 mm, strictly near the solar cone!).
            float dustGate = smoothstep(0.22, 0.65, forwardCone + grazing * 0.12) * clearFrame;
            if(dustGate > 0.005){
                vec2 dp1 = weatherRot67 * (uv * 78.0);
                vec3 dR1 = weatherHash23(floor(dp1) * 2.17 + 7.9);
                if(dR1.z > 0.68){
                    vec2 dRel = fract(dp1) - (0.16 + 0.68 * dR1.xy);
                    float dRadPhys = 0.013 + 0.012 * dR1.x;
                    float dRadEff = max(dRadPhys, fp * 78.0 * 0.9);
                    float d2 = dot(dRel, dRel);
                    float dCut = dRadEff * 1.45;
                    if(d2 < dCut * dCut){
                        float dArea = (dRadPhys * dRadPhys) / (dRadEff * dRadEff);
                        dustSpecks += (1.0 - smoothstep(0.0, dCut, sqrt(d2)))
                                    * min(1.0, dArea * 1.3) * (0.40 + 0.60 * dR1.y);
                    }
                }
                vec2 dp2 = weatherRot37 * (uv * 155.0) + vec2(19.2, -11.4);
                vec3 dR2 = weatherHash23(floor(dp2) * 3.11 + 14.3);
                if(dR2.z > 0.70){
                    vec2 dRel = fract(dp2) - (0.18 + 0.64 * dR2.xy);
                    float dRadPhys = 0.018 + 0.014 * dR2.x;
                    float dRadEff = max(dRadPhys, fp * 155.0 * 0.9);
                    float d2 = dot(dRel, dRel);
                    float dCut = dRadEff * 1.45;
                    if(d2 < dCut * dCut){
                        float dArea = (dRadPhys * dRadPhys) / (dRadEff * dRadEff);
                        dustSpecks += (1.0 - smoothstep(0.0, dCut, sqrt(d2)))
                                    * min(1.0, dArea * 1.3) * (0.35 + 0.65 * dR2.y) * 0.75;
                    }
                }
                dustSpecks *= dustGate;
            }
        }

        // Smooth two-lobe Cornette-Shanks Perspex forward Mie micro-haze veil around the sun,
        // modulated by subtle organic chamois film variance (gives unmistakable real acrylic
        // presence around the sun while staying crisp & clear over dark mountains/rails).
        const float g1 = 0.945, g2 = 0.80;
        const float c1 = 1.5 * (1.0 - g1 * g1) / (2.0 + g1 * g1);
        const float c2 = 1.5 * (1.0 - g2 * g2) / (2.0 + g2 * g2);
        float d1 = max(1e-4, 1.0 + g1 * g1 - 2.0 * g1 * mu);
        float d2 = max(1e-4, 1.0 + g2 * g2 - 2.0 * g2 * mu);
        float invD1 = inversesqrt(d1);
        float invD2 = inversesqrt(d2);
        float onePlusMu2 = 1.0 + mu * mu;
        float cs1 = c1 * onePlusMu2 * (invD1 * invD1 * invD1);
        float cs2 = c2 * onePlusMu2 * (invD2 * invD2 * invD2);
        float mieBase = (min(cs1 * 0.0062, 0.32) + cs2 * 0.013)
                      * (0.72 + 0.55 * grazing) * (0.50 + 0.50 * swirlWeight) * clearFrame;
        float filmNoise = 0.80;
        // Skip organic film noise outside the solar halo where modulation adds < 0.14/255.
        if(mieBase > 0.015){
            filmNoise += 0.20 * weatherNoise2(vec2(uv.x * 9.5, uv.y * 4.8) + vec2(2.3, -4.1))
                       + 0.09 * weatherNoise2(weatherRotN41 * (uv * 22.0));
        }
        mieVeil = mieBase * clamp(filmNoise, 0.52, 1.20);
    }

    // Subtle tight 1-cm rubber-seal gasket micro-crazing ONLY (zero bright white smoke/frosting!).
    float edgePatina = 0.0;
    float crazing = 0.0;
    if(edgeDist < 0.026){
        float edgeWarp = 0.004 * weatherNoise2(uv * 24.0 + 3.1);
        float sillBand = 1.0 - smoothstep(0.0, 0.020, max(0.0, edgeDist + edgeWarp));
        float grimeTex = 0.60 + 0.40 * weatherNoise2(uv * 48.0 - 4.7) * weatherFilter(fp * 48.0);
        edgePatina = sillBand * sillBand * clamp(grimeTex, 0.20, 1.0) * 0.35;

        if(edgeDist < 0.020){
            if(!haveHTan){
                vec3 scatter = v + l;
                vec2 hProj = vec2(dot(scatter, T), dot(scatter, B));
                float hLen2 = dot(hProj, hProj);
                hTan = hLen2 > 1e-6 ? hProj * inversesqrt(hLen2) : vec2(1.0, 0.0);
            }
            float crazeBand = 1.0 - smoothstep(0.0, 0.018, max(0.0, edgeDist + edgeWarp * 0.5));
            float cGlint = 0.0, cGroove = 0.0, cPhase = 0.0;
            vec2 cp = weatherRot37 * (uv * 72.0);
            weatherScratchHair(cp, fp * 72.0, weatherRot37 * hTan, 0.32, 0.004, 0.20, 36.0, 0.0, 3.14159, cGlint, cGroove, cPhase);
            crazing = crazeBand * crazeBand * (cGroove * 0.55 + 0.08 * sillBand) * 0.45;
        }
    }

    // Subtle Werner/Velinov RGB chromatic wave-optical diffraction tint (~20% iridescence).
    float rawGlint = clamp((hairGlint * 1.10 + crazing * 0.18 * sunDrive) * sunDrive, 0.0, 2.0);
    vec3 spectral = rawGlint > 0.0
        ? (0.86 + 0.20 * cos(diffPhase * vec3(0.84, 1.0, 1.18) + vec3(0.1, 0.9, 1.8)))
        : vec3(0.0);

    outA.glintRGB = spectral * rawGlint;
    outA.glint = rawGlint;
    outA.forwardHaze = clamp((hairGroove * 0.14 + dustSpecks * 0.18
                            + edgePatina * 0.12 + crazing * 0.16) * min(1.8, forwardCone) + mieVeil, 0.0, 0.80);
    outA.dust = clamp(dustSpecks * (0.08 + 0.95 * min(2.0, forwardCone) + 0.15 * grazing), 0.0, 1.1);
    outA.edgePatina = clamp(edgePatina, 0.0, 1.0);
    outA.crazing = clamp(crazing, 0.0, 1.0);
    outA.roughDelta = clamp(hairGroove * 0.025 + dustSpecks * 0.015
                          + edgePatina * 0.05 + crazing * 0.04 + mieVeil * 0.07, 0.0, 0.14);
    outA.normalPerturb = vec3(0.0);
    return outA;
}

AcrylicImperfection acrylicScratches(vec2 uv, vec3 v, vec3 l, vec3 n, vec3 T, vec3 B,
                                     float edgeDist, float swirlWeight){
    return acrylicScratches(uv, v, l, n, T, B, edgeDist, swirlWeight, 1.0);
}

AcrylicImperfection acrylicScratches(vec2 uv, vec3 v, vec3 l, vec3 n,
                                     float edgeDist, float swirlWeight){
    vec3 T, B;
    weatherBasis(n, T, B);
    return acrylicScratches(uv, v, l, n, T, B, edgeDist, swirlWeight);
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
};

// Sample a root field in a moving ray bundle through a distribution
// of upright fibres. At grazing incidence a single point on an infinitely
// thin textile would compress all the nap into transverse streaks.
vec3 feltPile(vec2 root,vec2 slope){
    vec2 p=weatherRot37*(root*715.);
    vec2 stepRay=weatherRot37*(slope*(.00048*715.));
    vec3 a=weatherNoiseGrad2(p);
    vec3 b=weatherNoiseGrad2(p+stepRay)+weatherNoiseGrad2(p-stepRay);
    vec3 c=weatherNoiseGrad2(p+2.*stepRay)+weatherNoiseGrad2(p-2.*stepRay);
    return .40*a+.24*b+.06*c;
}
CarpetRelief mattedCarpetFelt(vec3 p, vec2 uv,vec3 n,vec3 view){
    CarpetRelief c;
    vec2 xy = p.xy;
    vec2 fp2 = max(vec2(1e-5), fwidth(xy));
    float fpIso = min(fp2.x, fp2.y) * 0.72 + max(fp2.x, fp2.y) * 0.28;

    vec2 slope=(view/max(.14,abs(dot(n,view)))-n).xy;
    float fClump = weatherFilter(fpIso * 715.0);
    float fNap   = weatherFilter(fpIso * 680.0);
    float fFuzz  = weatherFilter(fpIso * 1240.0);

    float broad = weatherNoise2(xy * 18.0 + vec2(3.7, -5.2));
    vec2 q = xy + vec2(broad, -broad) * 0.0008;

    vec3 clump=feltPile(q,slope);
    float nap  = weatherNoise2(weatherRotN41 * (q * vec2(930.0, 1060.0)) + vec2(17.3, -8.4));
    float fuzz = (weatherHash(floor(weatherRot67 * (xy * 1180.0))) * 2.0 - 1.0) * fFuzz;

    float pileRaw = clump.x * .78 * fClump + nap * .17 * fNap + fuzz * .13;
    float height  = clamp(0.54 + 0.52 * pileRaw, 0.0, 1.0);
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
