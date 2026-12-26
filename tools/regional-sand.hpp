#pragma once
#include "regional-grid.hpp"
#include <array>
#include <cstdio>

namespace regional::sandlight {
// Infer both horizontal slopes from the same-orbit July / December
// photometry and December top-of-atmosphere / surface ratio. The latter
// carries incidence information even when the sand's intrinsic color varies.
struct Feature {
    std::array<double,6> value;
    double confidence;
};
inline Feature observation(float high,float low,float albedo){
    double p=std::clamp(3.*(high/std::max(1000.f,albedo)-.95),-1.,1.);
    double q=std::clamp(1.5*(low/std::max(900.f,high)-1.),-1.,1.);
    double t=std::clamp(1.5-std::abs(p),0.,1.);
    return {{1.,p,q,p*p,p*q,q*q},t*t*(3.-2.*t)};
}
struct Model {
    double coefficient[6]{};
    double sigma{};
    double operator()(const Feature &sample) const {
        double g=0.;
        for(int i=0;i<6;++i)g+=sample.value[i]*coefficient[i];
        return g;
    }
    void solve(double m[6][7]){
        for(int i=0;i<6;++i) {
            double v=m[i][i];
            if(!(v>1.e-8)) throw std::runtime_error("Degenerate sand photometry");
            for(int j=i;j<7;++j)m[i][j]/=v;
            for(int k=0;k<6;++k)if(k!=i) {
                double d=m[k][i];
                for(int j=i;j<7;++j)m[k][j]-=d*m[i][j];
            }
        }
        for(int i=0;i<6;++i)coefficient[i]=m[i][6];
    }
    // A six-term polynomial approximates the response on the upward
    // hemisphere. Fit *line-integrated* slopes against well-resolved
    // 120 m radar chords. Three robust iterations suppress changed dunes.
    void train(int axis,const std::vector<float> &z,const std::vector<float>& high,const std::vector<float>& low,const std::vector<float>& refl){
        constexpr int radius=6,n=fly::gridSide;
        for(int round=0;round<=3;++round) {
            double x[6][7]{};
            double weight=0.,error=0.;
            for(int j=radius;j<n-radius;j+=8)for(int i=radius;i<n-radius;i+=8){
                int k=j*n+i;
                Feature sample{};
                sample.confidence=1.;
                for(int r=-radius;r<=radius;++r){
                    int q=k+r*axis;
                    auto f=observation(high[q],low[q],refl[q]);
                    sample.confidence=std::min(sample.confidence,f.confidence);
                    double a=(r==-radius||r==radius)?.5:1.;
                    for(int t=0;t<6;++t)sample.value[t]+=f.value[t]*(a/(2*radius));
                }
                double target=(z[k+axis*radius]-z[k-axis*radius])/(20.*radius);
                double d=target-(*this)(sample);
                double w=sample.confidence;
                if(round)w*=.10/std::max(.10,std::abs(d));
                weight+=w;
                error+=w*d*d;
                for(int t=0;t<6;++t){
                    double a=sample.value[t]*w;
                    for(int b=0;b<6;++b)x[t][b]+=a*sample.value[b];
                    x[t][6]+=a*target;
                }
            }
            if(round<3)solve(x);
            else sigma=std::sqrt(error/weight);
        }
        std::printf("Slope RMS %.5f %c · coefficients",sigma,axis==1?'x':'y');
        for(double c:coefficient)std::printf(" %.5f",c);
        std::puts("");
    }
};

inline void fuse(std::vector<float> &z,std::vector<float> high,std::vector<float> low,const std::vector<float>& refl,float uncertainty=5.f) {
    constexpr int n=fly::gridSide;
    Model east,north;
    east.train(1,z,high,low,refl);north.train(n,z,high,low,refl);
    auto scale=[&](double rms){double t=std::min(6.,uncertainty/(10.*rms));return float(t*t);};
    float a=scale(east.sigma),b=scale(north.sigma);
    std::printf("Brightness · screens %.2f m %.2f m\n",10.*std::sqrt(a),10.*std::sqrt(b));
    for(int j=1;j<n-1;++j)for(int i=1;i<n-1;++i){
        int p=j*n+i;
        auto f=observation(high[p],low[p],refl[p]);
        auto dx=std::clamp(east(f),-.66,.66);
        auto dy=std::clamp(north(f),-.66,.66);
        high[p]=float(f.confidence*(10.*dx-.5*(z[p+1]-z[p-1])));
        low[p]=float(f.confidence*(10.*dy-.5*(z[p+n]-z[p-n])));
    }
    std::vector<float> rhs(z.size());
    for(int j=2;j<n-2;++j)for(int i=2;i<n-2;++i){
        int p=j*n+i;
        rhs[p]=.5f*a*(high[p-1]-high[p+1])+.5f*b*(low[p-n]-low[p+n]);
    }
    auto &prev=high,&u=low;
    std::fill(prev.begin(),prev.end(),0.f);
    std::fill(u.begin(),u.end(),0.f);
    // Screened Poisson integration of the predicted gradient correction.
    // Chebyshev semi-iteration with exact bounds [1, 1+4(a+b)] for the
    // five-point stencil. Optical gradients cannot shift the broad datum.
    double c=2.*(a+b),d=1.+c;
    double last=0.;
    for(int k=0;k<56;++k){
        double rho=k?1./(2.*d/c-last):c/d;
        float alpha=float(k?2.*rho/c:1./d);
        float beta=float(rho*last);
        last=rho;
        for(int j=1;j<n-1;++j)for(int i=1;i<n-1;++i){
            int p=j*n+i;
            prev[p]=alpha*(rhs[p]+a*(u[p-1]+u[p+1])+b*(u[p-n]+u[p+n]))-beta*prev[p];
        }
        prev.swap(u);
    }
    double residual=0.,change=0.;
    for(int j=1;j<n-1;++j)for(int i=1;i<n-1;++i){
        int p=j*n+i;
        double v=rhs[p]+a*(u[p-1]+u[p+1])+b*(u[p-n]+u[p+n])-d*u[p];
        residual+=v*v;change+=u[p]*u[p];
        z[p]+=u[p];
    }
    std::printf("Photometry · RMS change %.4f m · screened residual %.5f m\n",
                std::sqrt(change)/n,std::sqrt(residual)/n);
}
}

namespace regional {
// Surface model in metre units on a latitude-dependent survey grid.
// A Huber elevation fit preserves reliable returns. The Hessian penalty
// leaves planar slip faces unbiased, with a circular slope bound at repose.
inline void sand(regional::Survey &dem,float weight,float huber,int steps){
    int w=dem.w;
    std::vector<float> z=dem.z,prediction=dem.z;
    constexpr float mx=30.f/28.09f,my=30.f/30.77f;
    constexpr float tau=.30f,sigma=.037f;
    constexpr float bound=30.f*.66188656f; // tan(33.5 degrees)
    struct Dual {float xx,yy,xy,x,y;};
    std::vector<Dual> dual(z.size());
    for(int count=0;count<steps;++count) {
        for(int j=1;j<dem.h-1;++j){
            for(int i=1;i<w-1;++i){
                int k=j*w+i;
                auto p=prediction.data()+k;
                auto &q=dual[k];
                float xx=q.xx+sigma*mx*mx*(p[1]-2*p[0]+p[-1]);
                float yy=q.yy+sigma*my*my*(p[w]-2*p[0]+p[-w]);
                float xy=q.xy+sigma*.35355339f*mx*my*(p[w+1]-p[w-1]+p[-w-1]-p[-w+1]);
                float scale=weight/std::sqrt(std::max(weight*weight,xx*xx+yy*yy+xy*xy));
                float sx=q.x+sigma*.5f*mx*(p[1]-p[-1]);
                float sy=q.y+sigma*.5f*my*(p[w]-p[-w]);
                float shrink=1.f-(sigma*bound)/std::sqrt(std::max(sigma*sigma*bound*bound,sx*sx+sy*sy));
                q={xx*scale,yy*scale,xy*scale,sx*shrink,sy*shrink};
            }
        }
        for(int j=1;j<dem.h-1;++j){
            for(int i=1;i<w-1;++i){
                int k=j*w+i;
                auto q=dual.data()+k;
                float adj=mx*mx*(q[1].xx-2*q[0].xx+q[-1].xx)
                         +my*my*(q[w].yy-2*q[0].yy+q[-w].yy)
                         +.35355339f*mx*my*(q[w+1].xy-q[w-1].xy+q[-w-1].xy-q[-w+1].xy)
                         -.5f*mx*(q[1].x-q[-1].x)-.5f*my*(q[w].y-q[-w].y);
                float next=z[k]-tau*adj;
                next-=tau*std::clamp((next-dem.z[k])/(1+tau),-huber,huber);
                prediction[k]=2*next-z[k];
                z[k]=next;
            }
        }
    }
    dem.z.swap(z);
}
// Redistribute mass locally along an over-steep triangle. The sum of the
// three changes vanishes. Rotate the sweep to avoid a preferred direction.
inline void settle(std::vector<float> &z) {
    constexpr int n=fly::gridSide;
    constexpr float repose=6.4940759f; // 10 m * tan(33°)
    for (int step=0;step<96;++step) {
        int a=step&1?-1:1,b=step&2?-n:n;
        int offset=(a<0?1:0)+(b<0?n:0);
        for(int j=0;j<n-1;++j){
            auto row=z.data()+j*n+offset;
            for(int i=0;i<n-1;++i){
                auto p=row+i;
                float dx=p[a]-*p,dy=p[b]-*p;
                float g2=dx*dx+dy*dy;
                if(g2>repose*repose) {
                    float excess=1.f-repose/std::sqrt(g2);
                    float c=(dx+dy)*(excess/3.f);
                    *p+=c;
                    p[a]+=c-excess*dx;
                    p[b]+=c-excess*dy;
                }
            }
        }
    }
}

} // namespace regional
