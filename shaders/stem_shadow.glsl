// Index of curved stems in the static sun projection. See indexStems().
// The general solar map still carries the crown and upper branch shadows.
layout(binding=14,std430) readonly buffer Stems { uint stems[]; };

// Convolve both edges of the projected cylinder. The derivative of
// smoothstep has variance w² / 5. Add the box pixel variance l² / 12
// and the projected solar disc variance R² / 4.
float stemCover(float d,float r,float l2,float dz){
    float penumbra=.00465*dz/sunlight.z;
    float w=min(.58,sqrt(.000004+.41667*l2+1.25*penumbra*penumbra));
    return smoothstep(-w,w,r-d)-smoothstep(-w,w,-r-d);
}

vec2 stemVisibility(vec3 p,vec3 n,mat2 J,float beam){
    vec2 grid=solarCoord(p,sunlight.xyz,solarPlane);
    float edge=max(abs(grid.x),abs(grid.y));
    float foot=max(length(J[0]),length(J[1]));
    // Transfer the roughly 20 cm bole to the broad solar map as the
    // long axis of a terrain pixel passes through one stem diameter.
    float mixIn=(1.-smoothstep(.087,.21,foot))*(1.-smoothstep(.475,.5,edge));
    if(mixIn<=0.)return vec2(1.);
    uvec2 cell=min(uvec2((grid+.5)*1024.),uvec2(1023u));
    uint address=180u+cell.y*1024u+cell.x;
    uint first=stems[address],last=stems[address+1u];
    vec2 q=grid/solarPlane.z;
    vec2 hidden=vec2(0.);
    for(uint i=first;i<last;i++){
        uint ref=stems[i];
        uint k=ref&0xfffffffu,profile=(ref>>28u)*15u;
        vec2 axis=unpackHalf2x16(stems[k+3u]);
        mat2 yaw=mat2(axis,vec2(-axis.y,axis.x));
        vec2 scale=unpackHalf2x16(stems[k+4u]);
        vec2 shape=unpackHalf2x16(stems[profile+2u])*scale;
        float rise=shape.x,r=shape.y;
        float height=p.z-uintBitsToFloat(stems[k+2u]);
        vec2 v=q-uintBitsToFloat(uvec2(stems[k],stems[k+1u]));
        vec2 shear=sunlight.xy/sunlight.z;
        vec2 span=yaw*unpackHalf2x16(stems[profile])-rise*shear;
        vec2 bend=yaw*unpackHalf2x16(stems[profile+1u]);
        float lo=clamp(height/rise,0.,1.);
        // A vertical cylinder hides asin(r/d)/pi of the diffuse sky at
        // its foot. Limit this small-scale term to the root collar. The
        // field survey already includes the broad canopy occlusion.
        float root=length(v-lo*(span+(1.-lo)*bend));
        float u=min(1.,r/max(.001,root));
        float ambient=(.31831+.18*u*u*u)*u*(1.-smoothstep(2.*r,5.*r,root));
        hidden.y=max(hidden.y,ambient*(1.-smoothstep(.8,1.,lo)));
        if(beam==0.)continue;
        // Start on the chord. One tangent projection follows the actual
        // growth curve. Clip the buried part at the receiver elevation.
        float t=clamp(dot(v,span)/max(.0001,dot(span,span)),lo,1.);
        vec2 delta=v-t*(span+(1.-t)*bend);
        vec2 tangent=span+(1.-2.*t)*bend;
        t=clamp(t+dot(delta,tangent)/max(.0001,dot(tangent,tangent)),lo,1.);
        delta=v-t*(span+(1.-t)*bend);
        float d=length(delta);
        float flare=max(0.,max(.49-3.24*t,.155-.56*t));
        float radius=r*min(.9-.27*t+flare,7.68*(1.-t));
        // Project both pixel axes through the local receiver plane.
        vec2 normal=delta/max(.00001,d);
        normal+=n.xy*(dot(normal,sunlight.xy)/(sunlight.z*n.z));
        vec2 pixel=normal*J;
        float direct=stemCover(d,radius,dot(pixel,pixel),rise*t-height);
        // The four smaller limbs carry the shadow from the fork to the
        // canopy. Join two tapered segments at the midpoint of each arc.
        float resolution=1.-smoothstep(.45,1.3,foot/r);
        if(direct<1.&&resolution>0.){
            for(uint j=0u;j<4u;j++){
                float a=.54+.125*float(j);
                vec2 pivot=a*(span+(1.-a)*bend);
                uint row=profile+3u+j*3u;
                vec2 h=scale.x*unpackHalf2x16(stems[row+2u]);
                vec2 tip=yaw*unpackHalf2x16(stems[row])-h.x*shear;
                vec2 bow=yaw*unpackHalf2x16(stems[row+1u])-h.y*shear;
                vec2 halfBranch=(tip-pivot)*.5+bow;
                float s=clamp(.5*dot(v-pivot,halfBranch)/max(.0001,dot(halfBranch,halfBranch)),0.,.5);
                vec2 end=tip-pivot-halfBranch;
                float w=clamp(.5*dot(v-tip,end)/max(.0001,dot(end,end)),-.5,0.);
                vec2 x=v-pivot-(2.*s)*halfBranch,y=v-tip-(2.*w)*end;
                float b=dot(x,x)<dot(y,y)?s:1.+w;
                float f=sqrt(min(dot(x,x),dot(y,y)));
                float dz=mix(a*rise,h.x,b)+2.*min(b,1.-b)*h.y-height;
                float l=.48*r*min(sqrt(1.-.75*b),7.86*(1.-b))*smoothstep(0.,.04,dz);
                float limb=stemCover(f,l,foot*foot,dz);
                direct=max(direct,limb*resolution);
            }
        }
        hidden.x=max(hidden.x,direct);
    }
    return 1.-hidden*mixIn;
}
