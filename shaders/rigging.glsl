// A round source behind a cover, integrated against a Gaussian
// approximation to a pixel. The integral is unchanged at distance.
float bulb(float distance2, float sigma, float variance) {
    float a=sigma*sigma;
    float inv=1./(a+variance);
    return a*inv*exp2(-.72134752*distance2*inv);
}

// Position lamps are steadily illuminated. Identification, formation
// and close-formation lamps are installed and switched off. Their bulbs
// and filters still catch incident light.
vec3 airframeLights(float code, vec3 eyeLocal, vec3 footprint,
                    inout vec3 base, inout float rough) {
    float variance=dot(footprint,footprint)/24.;
    float radius=abs(code)<1.5?.021:.040;
    rough=sqrt(sqrt(.00065536+min(.10,2.*variance/(radius*radius))));
    const vec3 ruby=vec3(.195,.004,.003),emerald=vec3(.003,.101,.047);
    vec2 uv=details.xy;
    if(code>2.5) {
        vec3 tint=code<3.5?vec3(.215,.237,.251):code<4.5?ruby:code<5.5?emerald:
            code<6.5?vec3(.231,.104,.007):vec3(.009,.028,.072);
        vec2 q=uv-.010*vec2(eyeLocal.x,code<3.5?-eyeLocal.y:eyeLocal.y);
        float d=dot(q,q);
        base=tint*(.08+.43*bulb(d,.018,variance)+.83*bulb(d,.007,variance));
        return vec3(0);
    }
    // Local angular sectors with finite overlap around the 110° boundary.
    vec2 h=eyeLocal.xy*inversesqrt(max(1.e-6,dot(eyeLocal.xy,eyeLocal.xy)));
    float forward=smoothstep(-.40,-.28,h.y);
    float vertical=1.-.91*smoothstep(.04,.67,abs(eyeLocal.z));
    if(code>1.5) {
        vec2 q=uv-.014*vec2(eyeLocal.x,-eyeLocal.z);
        float centre=bulb(dot(q,q),.0075,variance);
        base=vec3(.080,.083,.086)*(.33+centre);
        return vec3(.55,.36,.19)*((.036+centre)*vertical*(1.-forward));
    }
    // The projected ray crosses a 4 mm acrylic sheet before reaching the
    // cavity. Store the displacement from the bulb in metres; the span
    // station is the same 6.423 m as the cover centre in wingLights().
    vec3 n=transpose(bodyAxes())*normalize(normal);
    vec3 inside=-refract(-eyeLocal,n,1./1.49);
    vec3 offset=vec3(localPos.x-code*6.423,uv);
    offset-=inside*(.004/max(.5,dot(n,inside)));
    float t=dot(offset,eyeLocal);
    vec3 delta=offset-eyeLocal*max(0.,t);
    float d=dot(delta,delta);
    float core=bulb(d,.014,variance),cup=bulb(d,.038,variance);
    base=(code<0.?ruby:emerald)*(.12+.62*cup+.68*core);
    float sector=smoothstep(-.075,.075,h.x*code)*forward;
    float peak=.125+.875*smoothstep(.78,.996,h.y);
    vec3 filtered=code<0.?vec3(.89,.008,.003):vec3(.000,.265,.092);
    return filtered*(sector*vertical*peak*(.012+core+.096*cup));
}
