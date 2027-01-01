// Development and prediction operate on the recording lattice. No signal
// from this stage enters the renderer's temporal reconstruction.
shared vec2 chroma[64],rowMoments[16],flow[4];
shared float a[64],b[64];
// Four orthonormal cosine modes. A tile contains four independent transforms.
const float c=.6532814824, s=.2705980501;
const mat4 basis=mat4(vec4(.5),vec4(c,s,-s,-c),vec4(.5,-.5,-.5,.5),vec4(s,-c,c,-s));
const mat4 inverseBasis=mat4(vec4(.5,c,.5,s),vec4(.5,s,-.5,-c),vec4(.5,-s,-.5,c),vec4(.5,-c,.5,-s));

// Each 4×4 block uses the same four basis vectors. Select by the two
// coordinate bits so the coefficients remain constants on the GPU.
vec4 cosineColumn(mat4 transform,int index) {
    return (index&1)==0 ? (index<2?transform[0]:transform[2])
                        : (index<2?transform[1]:transform[3]);
}

// The two half-words of a PCG permutation supply a centred unit-variance
// triangular deviate. Sample by sensor address and recording interval.
float photocharge(){
    uvec2 id=gl_GlobalInvocationID.xy;
    uint tick=uint(max(0.,floor((-1.-sensor.w)*30.+.5)));
    uint state=id.x*747796405u+id.y*0x9e3779b9u+tick*0x85ebca77u+2891336453u;
    uint bits=((state>>((state>>28u)+4u))^state)*277803737u;
    bits^=bits>>22u;
    return (float((bits&65535u)+(bits>>16u))-65535.)*(2.44949/65536.);
}

// Transfer the low-frequency colour differences of the denoised planes
// while retaining irradiance from the full-band luminance channel.
vec3 develop(vec3 light,vec3 detailGuideRGB,vec3 psfTight,float lumW,float logMean,
             float irradiance,float cornerSoft,float softness,float dispersion,float core,
             float nearDisc){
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
    float agreement=1./(1.+(1.8+8.*smoothstep(.22,.56,lumT))*excursion*excursion);
    vec3 broadColour=(guide-g)*mix(ratio,sqrt(ratio),.50)*agreement;
    vec3 chromaError=(broadColour-(light-level))/(level+.0006);
    float share=(.95-.68*dispersion)/(1.+1.6*dot(chromaError,chromaError));
    vec3 colour=mix(light-level,broadColour,share);
    vec3 signal=max(vec3(0.),level+colour*(1.+.076*smoothstep(.08,.32,level)));
    // A photosite well of about 6500 electrons saturates near 2.1
    // exposed units. Keep the unpooled luma variance where the centre
    // and integrated footprint disagree. Denoise flat fields and blacks.
    float contrastEnergy=abs(irradiance-core)/(.060+irradiance+core);
    // Pool more of the variance where the colour planes disagree.
    float chargeWeight=smoothstep(.015,.16,contrastEnergy)*smoothstep(.018,.11,level)
                      *(1.-.45*dispersion);
    signal+=chargeWeight*sqrt(level*.000322+.00038*.00038)*photocharge();

    // Give specular returns finite code headroom. Delay quantization
    // until after the luminance detail stage and colour subsampling.
    float whiteScale=1.+.092*smoothstep(.67,.97,level);
    vec3 rgb=encodeSRGB(cameraResponse(signal*gain)*whiteScale);
    float y=dot(weights,rgb);

    // The pooled estimate has a much lower shot-noise floor.
    float variance=.00038*.00038+2.2e-6*level;
    float diff=irradiance-base;
    float snr=diff*diff/(diff*diff+9.*variance);
    float residual=diff/(.045+irradiance+base);
    float broad=(base-lumT)/(.065+base+lumT);
    // Recover low-key transitions sooner where optical scatter has
    // reduced the fine band. Exclude shutter blur from this decision.
    float dim=1.-smoothstep(.115,.23,lumT);
    float coherence=smoothstep(.00045,.009-.004*dim*nearDisc,residual*broad);
    float glint=smoothstep(.22,.40,irradiance)*smoothstep(.07,.24,residual);
    float edge=mix(.56,1.55,smoothstep(.045,.20,irradiance));
    // Protect both large sunlit surfaces and isolated glints against
    // overshoot. Preserve gain on fainter markings in low light.
    float highlight=max(dim*glint,smoothstep(.45,.76,irradiance));
    edge*=1.-.20*highlight*(1.-dispersion);
    // Dark fringes beside a bright return can carry sharp detail.
    // Limit recovery where most of the measured energy is stray light.
    float direct=smoothstep(.19,.56,irradiance/(level+.002));
    float shadow=direct*coherence*(1.-smoothstep(.014,.073,irradiance));
    float negative=.054+(.10+.98*dispersion*dispersion)*shadow;
    // Restore the dark side in dim surroundings only above the noise
    // floor and on a sufficiently large negative residual.
    negative+=.21*dim*coherence*direct*smoothstep(.015,.035,irradiance)
             *smoothstep(.05,.17,-residual);
    float contrast=(residual>0.?edge:negative)*residual*(.11+.89*max(coherence,.88*glint));
    // Leave room for the first colour channel approaching saturation.
    float peak=max(rgb.r,max(rgb.g,rgb.b));
    float headroom=max(0.,residual>0.?1.-mix(y,peak,.60):y);
    float confidence=snr*(1.-.48*cornerSoft)/(1.+.90*softness);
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
    b[i]=dot(row,cosineColumn(basis,x));
    if(x==0)rowMoments[i>>2]=vec2(dot(row,vec4(.25)),dot(row,row));
    int h=i&~9;
    // One quantized pair per 2x2 square, BT.709 studio-range chroma.
    vec2 subChroma=.25*(chroma[h]+chroma[h+1]+chroma[h+8]+chroma[h+9]);
    vec2 uv709=round(subChroma*224.)*(1./224.);
    barrier();
    float coeff=dot(vec4(b[w],b[w+8],b[w+16],b[w+24]),cosineColumn(basis,z));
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
    b[i]=dot(vec4(a[w],a[w+8],a[w+16],a[w+24]),cosineColumn(inverseBasis,z));
    barrier();
    float Y=prediction+dot(vec4(b[u],b[u+1],b[u+2],b[u+3]),cosineColumn(inverseBasis,x));
    return vec3(Y+1.5748*uv709.y,Y-dot(uv709,vec2(.187324,.468124)),Y+1.8556*uv709.x);
}
