// Atmosphere lengths in kilometres. Coefficients match engine/air.hpp.
const float radius = 6371., airTop = 96., outer = radius+airTop;
const float H = sqrt(airTop*(2.*radius+airTop));
const vec3 rayleigh = vec3(.005802,.013558,.033100);
const vec3 ozone = vec3(.000650,.001881,.000085);
const float mie = .003996, mieLoss = .004440;

float tangentDistance(float h) { return sqrt(h*(2.*radius+h)); }
float horizon(float h) { return -tangentDistance(h)/(radius+h); }
float toSpace(float h,float mu) {
    float x=(radius+h)*mu;
    return sqrt(x*x+(airTop-h)*(outer+radius+h))-x;
}

vec3 atLut(sampler2D lut,vec2 coords) {
    vec2 size=textureSize(lut,0);
    return textureLod(lut,(coords*(size-1.)+.5)/size,0.).rgb;
}

vec3 sunlight(sampler2D lut,float h,float mu) {
    h=clamp(h,0.,airTop);
    if(mu<horizon(h))return vec3(0);
    float rho=tangentDistance(h),lo=airTop-h;
    return atLut(lut,vec2((toSpace(h,mu)-lo)/(rho+H-lo),rho/H));
}

vec3 indirect(sampler2D lut,float h,float mu) {
    float t=sign(mu)*(sqrt(.04+3.2*abs(mu))-.2)/1.6;
    const float lo=(sqrt(.68)-.2)/1.6;
    return atLut(lut,vec2((t+lo)/(1.+lo),sqrt(clamp(h/airTop,0.,1.))));
}

vec2 scatteringPhase(float cosTheta) {
    const float g=.80;
    float phaseR=.05968310365*(1.+cosTheta*cosTheta);
    float k=inversesqrt(1.+g*g-2.*g*cosTheta);
    return vec2(phaseR,phaseR*2.*(1.-g*g)/(2.+g*g)*k*k*k);
}
vec3 pathWeight(vec3 tau,vec3 tr,vec3 sigma) {
    return max(1.-tr,tau*(1.-.5*tau))/sigma;
}
