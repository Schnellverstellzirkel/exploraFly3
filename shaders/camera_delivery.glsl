// Development and prediction operate on the recording lattice. No signal
// from this stage enters the renderer's temporal reconstruction.
shared vec2 chroma[64],rowMoments[16],flow[4];
shared float a[64],b[64];
// Four orthonormal cosine modes. A tile contains four independent transforms.
const float c=.6532814824, s=.2705980501;
const mat4 basis=mat4(vec4(.5),vec4(c,s,-s,-c),vec4(.5,-.5,-.5,.5),vec4(s,-c,c,-s));
const mat4 inverseBasis=mat4(vec4(.5,c,.5,s),vec4(.5,s,-.5,-c),vec4(.5,-s,-.5,c),vec4(.5,-c,.5,-s));

// Transfer the low-frequency colour differences of the denoised planes
// while retaining irradiance from the full-band luminance channel.
vec3 develop(vec3 light,vec3 detailGuideRGB,vec3 psfTight,float lumW,float logMean,
             float irradiance,float cornerSoft,float softness,float dispersion){
    float level=dot(light,weights);
    float base=dot(detailGuideRGB,weights);
    float lumT=dot(psfTight,weights);
    // Keep a bright opening from setting the gain of its dark frame.
    // A broad shadow supports more gain than a narrow black line. The
    // floor caps amplification of read noise and leaves zero at zero.
    float stopsFromBase=stops(level)-logMean;
    float guided=stopsFromBase/(1.+1.8*stopsFromBase*stopsFromBase);
    float key=level*exp2(-.58*guided);
    float backlit=smoothstep(.04,.40,lumW);
    // A rational falloff leaves a positive log slope through the
    // shadow-to-midtone transition, even at full meter compression.
    float shade=(.012*.012)/(.012*.012+lumW*lumW);
    float range=.652+.105*sensor.x+.042*backlit;
    float pivot2=.014+.002*backlit+.023*shade;
    float gain=exp2(.5*range*log2(1.+pivot2/(key*key+blackFloor*blackFloor)));

    // A black edge in a bright surround has optical veiling light.
    // Back off shadow recovery only in proportion to that surround.
    float veil=max(0.,lumW-level)/(.012+lumW);
    gain*=1.-.58*veil*(1.-smoothstep(.002,.014,level));

    // Reconstruct chromaticity over the wider support, interpolating
    // between linear and square-root transfer of colour differences.
    // Reject neighbours with a different hue or strong local dispersion.
    vec3 guide=mix(detailGuideRGB,psfTight,.82);
    float g=dot(guide,weights);
    float ratio=level/max(g,blackFloor);
    // Reduce low-frequency colour transfer where the guide spans
    // different irradiances. Matching irradiances retain full gain.
    float excursion=(level-g)/(level+g+blackFloor);
    float agreement=1./(1.+1.8*excursion*excursion);
    vec3 broadColour=(guide-g)*mix(ratio,sqrt(ratio),.50)*agreement;
    vec3 chromaError=(broadColour-(light-level))/(level+.0006);
    float share=(.95-.68*dispersion)/(1.+1.6*dot(chromaError,chromaError));
    vec3 colour=mix(light-level,broadColour,share);
    vec3 signal=max(vec3(0.),level+colour*(1.+.076*smoothstep(.08,.32,level)));
    // Give specular returns finite code headroom. Delay quantization
    // until after the luminance detail stage and colour subsampling.
    float whiteScale=1.+.092*smoothstep(.67,.97,level);
    vec3 rgb=encodeSRGB(cameraResponse(signal*gain)*whiteScale);
    float y=dot(weights,rgb);

    // Poisson / read variance in exposed units after integration.
    // Estimate detail energy above the noise floor, without stamping
    // spatially independent grain onto already denoised video.
    float variance=.00038*.00038+2.2e-6*level;
    float diff=irradiance-base;
    float snr=diff*diff/(diff*diff+9.*variance);
    float residual=diff/(.045+irradiance+base);
    float broad=(base-lumT)/(.065+base+lumT);
    float coherence=smoothstep(.00045,.009,residual*broad);
    float glint=smoothstep(.22,.40,irradiance)*smoothstep(.07,.24,residual);
    float edge=mix(.56,1.55,smoothstep(.045,.20,irradiance));
    float contrast=(residual>0.?edge:.054)*residual*(.17+.83*max(coherence,.88*glint));
    float headroom=max(0.,residual>0.?1.-y:y);
    float confidence=snr*(1.-.48*cornerSoft)/(1.+.80*softness);
    float delta=contrast*confidence*headroom/(headroom+.035+abs(contrast));
    return clamp(rgb+delta,vec3(0.),vec3(1.));
}

vec3 deliver(vec3 rgb,vec2 v,vec2 uv,vec2 pitch,bool predicting){
    int i=int(gl_LocalInvocationIndex);
    int x=i&3, z=(i>>3)&3;
    int group=((i>>2)&1)+2*(i>>5);
    float y=dot(weights,rgb);
    if(x==2&&z==2)flow[group]=.25*round(4.*v);
    chroma[i]=vec2(rgb.b-y,rgb.r-y)*vec2(.5389,.635);
    barrier();
    // Displacements are in display updates. Express their size over a
    // 30 Hz recording interval for consistent masking at high refresh.
    vec2 mv=flow[group];
    vec2 previous=uv+mv*pitch;
    // sensor.z is Sensor::scanSeconds divided by the last sample time.
    const float scanSeconds=.01281;
    float motion=length(mv)*abs(sensor.z)/(scanSeconds*30.);
    float prediction=0.;
    float innovation=y;
    if(predicting && all(lessThan(abs(previous-.5),vec2(.5)))) {
        prediction=dot(weights,textureLod(referencePicture,previous,0.).rgb);
        innovation-=prediction;
        float trust=(1.-smoothstep(.006,.026,abs(innovation)))*
                    (1.-smoothstep(.4,1.8,length(mv-v)));
        innovation*=1.-.56*trust;
    }
    a[i]=innovation;
    barrier();
    int u=i-x, w=i-z*8;
    vec4 row=vec4(a[u],a[u+1],a[u+2],a[u+3]);
    b[i]=dot(row,basis[x]);
    if(x==0)rowMoments[i>>2]=vec2(dot(row,vec4(.25)),dot(row,row));
    int h=i&~9;
    // One quantized pair per 2x2 square, BT.709 studio-range chroma.
    vec2 subChroma=.25*(chroma[h]+chroma[h+1]+chroma[h+8]+chroma[h+9]);
    vec2 uv709=round(subChroma*224.)*(1./224.);
    barrier();
    float coeff=dot(vec4(b[w],b[w+8],b[w+16],b[w+24]),basis[z]);
    // The sum of the four row means is the DC coefficient of this
    // orthonormal transform. By Parseval the rest of the squared
    // signal is AC energy. Code quiet patches and DC more finely.
    int r=w>>2;
    vec2 moments=rowMoments[r]+rowMoments[r+2]+rowMoments[r+4]+rowMoments[r+6];
    float energy=max(0.,moments.y-moments.x*moments.x);
    float masking=energy/(energy+.015);
    float stepSize=(x+z)==0?.005:.010+.0035*float(x+z);
    stepSize*=1.+.42*masking+.38*smoothstep(1.5,16.,motion);
    a[i]=round(coeff/stepSize)*stepSize;
    barrier();
    b[i]=dot(vec4(a[w],a[w+8],a[w+16],a[w+24]),inverseBasis[z]);
    barrier();
    float Y=prediction+dot(vec4(b[u],b[u+1],b[u+2],b[u+3]),inverseBasis[x]);
    return vec3(Y+1.5748*uv709.y,Y-dot(uv709,vec2(.187324,.468124)),Y+1.8556*uv709.x);
}
