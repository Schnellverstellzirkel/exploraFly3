// Same through-glass path as the cowl. s is signed half-span (metres),
// x the chord fraction. The panel joins stay on the moving skins.
vec3 wingFinish(vec3 n,vec3 v,vec3 light) {
    if(part==WingTipLight){
        vec3 lens=dot(local,airframe()[0])<0.?vec3(.39,.008,.006):vec3(.005,.15,.043);
        return lens+vec3(.74)*pow(max(0.,dot(reflect(-v,n),light)),32.);
    }
    float s=abs(tex.x),x=tex.y;
    vec2 p=vec2(s,x*1.35433);
    vec2 fw=max(fwidth(p),vec2(.0001));
    float joints=band(s-2.62,.0017,fw.x)+band(s-4.65,.0025,fw.x);
    float gap=band(x-.8,.0032,fw.y/1.35433)*step(s,4.65);
    float shade=1.-.56*joints-.82*gap;
    float lane=smoothstep(.22,.225,x)*(1.-smoothstep(.88,.884,s));
    float red=smoothstep(4.65,4.68,s);
    vec3 surface=mix(vec3(.64,.738,.81),vec3(.24,.026,.032),red);
    surface=mix(surface,vec3(.064,.075,.082),lane);
    // Fuel tank inspection covers and annular filler plate in the inner
    // bay. Use metre-scale footprints for the thin lips and screw line.
    float pixel=length(fw);
    vec2 plate=p-vec2(1.33,.579);
    float r=length(plate);
    float rim=band(r-.084,.003,pixel);
    surface=mix(surface,vec3(.168,.188,.19),rim);
    surface=mix(surface,vec3(.322,.329,.328),band(r,.064,pixel));
    surface+=vec3(.25)*rectInk(plate,vec2(.039,.008),pixel);
    EnamelWeather ew=agedEnamel(local,n,.34);
    vec3 np=normalize(n+ew.normalPerturb);
    float nl=max(0.,dot(np,light));
    float highlight=cabinGGX(np,v,light,.36);
    vec3 sky=vec3(.45,.55,.69)*(.75+.25*np.z);
    return max(0.,shade)*surface*(sky+nl*vec3(1.,.96,.89))*ew.albedoMult+
           vec3(.14,.155,.16)*highlight*(1.-lane);
}
