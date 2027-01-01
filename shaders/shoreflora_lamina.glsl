// The two signs of the source/view product distinguish transmission
// and reflection without classifying an entire shoot at once.
vec3 dwarfLeaf(vec3 n,float gain,float tintScale,float footprint) {
    float nl=dot(n,sunray.xyz),nv=dot(n,viewer.xyz);
    float facing=nl*nv;
    float depth=abs(nl);
    float openness=viewer.w;
    float wax=smoothstep(.15,.32,gain);
    vec3 tint=mix(vec3(.108,.083,.035),vec3(.084,.128,.029),openness);
    tint*=gain*2.5*tintScale*(.98+.50*openness);
    vec3 scatter=tint*depth*mix(mix(vec3(.32,.43,.13),vec3(1.),step(0.,facing)),vec3(.76),min(.75,footprint));
    // Finite glints broaden as one pixel approaches a whole blade.
    vec3 h=sunray.xyz+viewer.xyz;
    float nh=dot(n,h);
    float hh=max(.015,dot(h,h));
    float a2=.034+.42*footprint;
    float den=1.-(1.-a2)*clamp(nh*nh/hh,0.,1.);
    float f=.035+.17*pow(max(0.,1.-.25*hh),5.);
    float highlight=step(0.,facing)*f*a2/(4.*max(.19,abs(nv))*den*den);
    return radiance*tint+sunray.w*direct.rgb*(scatter+wax*highlight);
}
