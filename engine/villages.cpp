#include "villages.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>

namespace fly {
namespace {
using village::Roof;

struct alignas(16) Instance {
    F4 origin; // camera-relative base and depth of foundation
    uint32_t axis,dimension,finish,noise;
};
static_assert(sizeof(Instance)==32);

uint32_t mixBits(uint32_t x) {
    x^=x>>16; x*=0x7feb352du;
    x^=x>>15; x*=0x846ca68bu;
    return x^(x>>16);
}
uint32_t snorm(double x){return uint16_t(std::lround(32767*x));}

Villages::Building placeRoof(const Terrain& field, Point centre, Roof r) {
    Point p=centre+V3{r.east/64.,r.north/64.,0};
    double angle=r.turn*(pi/32768);
    V3 u{std::cos(angle),std::sin(angle),0},v=cross(zenith,u);
    double a=r.length*.125,b=r.width*.125,eave=r.eave/16.,rise=r.rise/16.;
    // Sample the actual game terrain inside the walls, including the uphill
    // corners. Let a foundation absorb differences between the survey and DTM.
    double ground=field.ground(p),low=ground,high=ground;
    for(int x=-2;x<=2;++x){
        for(int y=-2;y<=2;++y){
            double h=field.ground(p+u*((a-.29)*x*.5)+v*((b-.29)*y*.5));
            low=std::min(low,h);
            high=std::max(high,h);
        }
    }
    p.z=std::max(ground,high+.9-eave);
    double skirt=p.z-low+2.5;
    // Maximal envelope includes the eaves, chimney cap and subgrade support.
    double z=std::max(skirt,eave+rise+1.6);
    float radius=float(std::sqrt(a*a+b*b+z*z)+2.);
    uint32_t shape=uint32_t(r.length)|(uint32_t(r.width)<<8)|(uint32_t(r.eave)<<16)|
                   (uint32_t(r.rise)<<24);
    uint32_t finish=uint32_t(r.use)|(uint32_t(r.variant)<<8);
    // Bound a sloped receiver slab against the loaded height field. Every
    // bilinear terrain sample lies in the convex hull of its four corner
    // residuals. Include all cells touched by the footprint plus a solar ray.
    auto enc=[](double t){return int8_t(std::lround(127*std::clamp(t,-1.,1.)));};
    V3 gradient=field.gradient(p.x,p.y,15.);
    int8_t gx=enc(gradient.x),gy=enc(gradient.y);
    finish|=(uint32_t(uint8_t(gx))<<16)|(uint32_t(uint8_t(gy))<<24);
    double inner=0,outer=0;
    int ix=int((p.x-field.origin.x)/gridStep);
    int iy=int((p.y-field.origin.y)/gridStep);
    int step=int(std::ceil((std::hypot(a,b)+76)/gridStep))+1;
    for(int y=std::max(0,iy-step);y<std::min(field.height,iy+step+2);++y){
        for(int x=std::max(0,ix-step);x<std::min(field.width,ix+step+2);++x){
            V3 d{(field.origin.x-p.x)+x*gridStep,(field.origin.y-p.y)+y*gridStep,0};
            double residual=altitude(field.values[y*field.width+x])-p.z-(d.x*gx+d.y*gy)/127.;
            double distance=std::max(std::abs(dot(d,u))-a,std::abs(dot(d,v))-b);
            if(distance<=16.+gridStep*1.415)inner=std::max(inner,std::abs(residual));
            outer=std::max(outer,std::abs(residual));
        }
    }
    uint32_t seed=mixBits(uint32_t(r.east)^mixBits(uint32_t(r.north)))&65535u;
    seed|=uint32_t(std::min(255.,std::ceil(8.*inner)))<<16;
    seed|=uint32_t(std::min(255.,std::ceil(2.*outer)))<<24;
    return {p,radius,float(skirt),snorm(u.x)|(snorm(u.y)<<16),shape,finish,seed};
}

void read(const Terrain& field,unsigned i,unsigned j,std::vector<Villages::Building>& dest){
    Region id=field.regions.at(i,j);
    if(unsigned(id)>=filenames.size())return;
    std::string path="assets/"+std::string(filenames[unsigned(id)]);
    path.replace(path.size()-3,3,"efb");
    std::ifstream in(path,std::ios::binary);
    if(!in){
        if(id==Region::olden)throw std::runtime_error("Missing "+path);
        return;
    }
    village::Header h{};
    if(!in.read(reinterpret_cast<char*>(&h),sizeof h)||h.magic!=village::Header{}.magic||
       h.region!=unsigned(id)||h.reserved||h.count>65536)throw std::runtime_error("Bad building data "+path);
    Point centre=field.origin+V3{(i+.5)*regionWidth,(j+.5)*regionWidth,0};
    dest.reserve(dest.size()+h.count);
    for(uint32_t k=0;k<h.count;++k){
        Roof r{};
        if(!in.read(reinterpret_cast<char*>(&r),sizeof r)||!r.valid())
            throw std::runtime_error("Invalid roof "+path);
        dest.push_back(placeRoof(field,centre,r));
    }
    if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Unexpected building data "+path);
}
} // namespace

void Villages::place(const Terrain& field){
    roofs.clear();
    if(!field.surveyPath.empty())return;
    for(int y=0;y<field.height/gridSide;++y)
        for(int x=0;x<field.width/gridSide;++x)read(field,x,y,roofs);
}

uint32_t Villages::packVisible(const Camera& camera,VkExtent2D size,void* destination) {
    const auto lens=camera.lens(double(size.width)/size.height);
    const double tx=lens.right.w*(1.+std::abs(lens.offset.x));
    const double ty=lens.up.w*(1.+std::abs(lens.offset.y));
    const double sx=std::sqrt(1.+tx*tx),sy=std::sqrt(1.+ty*ty);
    const double metresPerPixel=2.*lens.up.w/size.height;
    const auto capacity=uint32_t(roofs.size());
    auto cursor=static_cast<char*>(destination);
    uint32_t coarse=0,fine=capacity;
    for(const auto& item:roofs){
        V3 d=item.anchor-camera.eye;
        double horizontal=d.x*d.x+d.y*d.y;
        if(horizontal>64000.*64000.)continue;
        // First term of the camera tangent-frame drop. Error <.082 m out to
        // 64 km and covered by the sphere margin. Vertices use full dropAt().
        d.z-=horizontal*(.5/6371000.);
        double f=dot(d,camera.axes.forward);
        double envelope=item.radius+(shadows?76.:0.);
        if(f+envelope<camera.nearPlane||
           std::abs(dot(d,camera.axes.right))>f*tx+envelope*sx||
           std::abs(dot(d,camera.axes.up))>f*ty+envelope*sy)continue;
        auto at=(f-item.radius)*metresPerPixel<.22?--fine:coarse++;
        Instance value{pack(item.anchor-camera.eye,item.skirt),item.axis,item.dimension,item.finish,item.noise};
        std::memcpy(cursor+at*sizeof value,&value,sizeof value);
    }
    uint32_t extras=0;
    for(size_t i=0;i<extensions.size();++i){
        auto& e=extensions[i];
        V3 d=e.anchor-camera.eye;
        double horizontal=d.x*d.x+d.y*d.y;
        e.visible=false;
        if(horizontal>64000.*64000.)continue;
        d.z-=horizontal*(.5/6371000.);
        double f=dot(d,camera.axes.forward);
        double envelope=e.radius+(shadows && e.dimension?76.:0.);
        if(f+envelope<camera.nearPlane||
           std::abs(dot(d,camera.axes.right))>f*tx+envelope*sx||
           std::abs(dot(d,camera.axes.up))>f*ty+envelope*sy)continue;
        e.visible=true;
        ++extras;
        Instance value{pack(e.anchor-camera.eye,e.centreZ),e.axis,e.dimension,255u,e.offset};
        std::memcpy(cursor+(capacity+i)*sizeof value,&value,sizeof value);
    }
    batches[0]={0,coarse};
    batches[1]={fine,capacity-fine};
    return coarse+capacity-fine+extras;
}
} // namespace fly

namespace fly {
namespace {
// Local position = (A*x, B*y, H*wall + R*rise) + offset. Negative wall
// anchors the cut to the foundation. The loft seam follows the actual roof.
struct Node{
    float x,y,h,r,dx,dy,dz;
    Node by(float m,float n,float z)const{return {x,y,h,r,dx+m,dy+n,dz+z};}
};
struct Packed {
    uint32_t rule,scale,xy;
    float dz;
};
static_assert(sizeof(Packed)==16);
enum Face:unsigned { side,gable,tiles,soffit,fascia,brick,cap,gutter,timber,footing };
enum Part:unsigned { full,hearth,porch };
enum Normal:unsigned { px,nx,py,ny,pz,nz,upY,downY,underY,underMinusY };

struct Pattern {
    std::vector<Packed> corners;
    std::vector<uint16_t> indices;
    Part part=full;
    bool detail{};

    static uint32_t weight(float x){return uint8_t(std::lround(127*x));}
    uint16_t corner(Node p,Normal n,Face mat){
        if(corners.size()>=65535)throw std::runtime_error("Building template too large");
        uint32_t rule=unsigned(mat)|(unsigned(n)<<4)|(unsigned(part)<<8)|(unsigned(detail)<<12);
        uint32_t scale=weight(p.x)|(weight(p.y)<<8)|(weight(p.h)<<16)|(weight(p.r)<<24);
        uint32_t xy=snorm(p.dx*.125f)|(snorm(p.dy*.125f)<<16);
        corners.push_back({rule,scale,xy,p.dz});
        return uint16_t(corners.size()-1);
    }
    void tri(Face mat,Normal n,Node a,Node b,Node c){
        indices.push_back(corner(a,n,mat));
        indices.push_back(corner(b,n,mat));
        indices.push_back(corner(c,n,mat));
    }
    void quad(Face mat,Normal n,Node a,Node b,Node c,Node d){
        auto i=corner(a,n,mat),j=corner(b,n,mat),k=corner(c,n,mat),l=corner(d,n,mat);
        indices.insert(indices.end(),{i,j,k,i,k,l});
    }

    // Axis aligned volumes have two opposite corners. No bottom on shapes
    // whose bases are buried in the terrain or roof.
    void box(Face mat,Node lo,Node hi,bool bottom=true){
        auto cornerAt=[&](int i,int j,int k){
            const auto& x=i?hi:lo;
            const auto& y=j?hi:lo;
            const auto& z=k?hi:lo;
            return Node{x.x,y.y,z.h,z.r,x.dx,y.dy,z.dz};
        };
        auto a=cornerAt(0,0,0),b=cornerAt(1,0,0),c=cornerAt(1,1,0),d=cornerAt(0,1,0);
        auto e=cornerAt(0,0,1),f=cornerAt(1,0,1),g=cornerAt(1,1,1),h=cornerAt(0,1,1);
        quad(mat,ny,a,b,f,e);quad(mat,px,b,c,g,f);
        quad(mat,py,c,d,h,g);quad(mat,nx,d,a,e,h);
        quad(mat,pz,e,f,g,h);
        if(bottom)quad(mat,nz,d,c,b,a);
    }

    Villages::Extension extend(const village::Structure& mesh){
        if(mesh.vertices.empty() || mesh.vertices.size()>65536 || mesh.indices.empty() ||
           mesh.indices.size()%3 || mesh.indices.size()>UINT32_MAX-indices.size())
            throw std::runtime_error("Bad settlement extension");
        auto vertexOffset=int32_t(corners.size());
        auto start=uint32_t(indices.size());
        double radius=0;
        auto pigment=[](double v){
            if(!(v>=0 && v<=1))throw std::runtime_error("Bad settlement colour");
            return uint32_t(std::lround(255*std::sqrt(v)));
        };
        for(auto& x:mesh.vertices){
            V3 p=x.position,n=unit(x.normal,zenith);
            if(!(std::abs(p.x)<=64 && std::abs(p.y)<=64 && std::abs(p.z)<=512) ||
               x.material>village::Surface::wood || !(norm2(x.normal)>.001 && norm2(x.normal)<10.))
                throw std::runtime_error("Bad settlement vertex");
            radius=std::max(radius,norm2(p));
            uint32_t rule=10u|(unsigned(x.material)<<4)|(weight(n.x)<<8)|(weight(n.y)<<16)|(weight(n.z)<<24);
            uint32_t position=snorm(p.x/64.)|(snorm(p.y/64.)<<16);
            uint32_t dye=pigment(x.linear.x)|(pigment(x.linear.y)<<8)|(pigment(x.linear.z)<<16)|
                          (pigment(x.occlusion)<<24);
            corners.push_back({rule,position,dye,float(p.z)});
        }
        for(auto i:mesh.indices){
            if(i>=mesh.vertices.size())throw std::runtime_error("Bad settlement triangle");
            indices.push_back(i);
        }
        Villages::Extension extension{mesh.origin,float(std::sqrt(radius)+.25),vertexOffset,
                                    {start,uint32_t(mesh.indices.size())}};
        auto& deck=mesh.deck;
        if(deck.halfLength>0){
            if(!(deck.halfLength<=31.875&&deck.halfWidth>0&&deck.halfWidth<=31.875&&
                 deck.thickness>0&&deck.thickness<=15.9375&&std::isfinite(deck.angle)&&
                 std::abs(deck.centre.x)<=64&&std::abs(deck.centre.y)<=64&&std::abs(deck.centre.z)<=512))
                throw std::runtime_error("Bad settlement shadow box");
            extension.axis=snorm(std::cos(deck.angle))|(snorm(std::sin(deck.angle))<<16);
            extension.dimension=uint32_t(std::lround(8*deck.halfLength))|
                       (uint32_t(std::lround(8*deck.halfWidth))<<8)|
                       (uint32_t(std::lround(16*deck.thickness))<<16);
            extension.offset=snorm(deck.centre.x/64.)|(snorm(deck.centre.y/64.)<<16);
            extension.centreZ=float(deck.centre.z);
        }
        return extension;
    }

    void mass(){
        constexpr float inset=.29f;
        auto inner=[](float x,float y,float h=1.f){
            return Node{x,y,h,0,-inset*x,-inset*y,0};
        };
        for(float s:{-1.f,1.f}){
            quad(side,s>0?py:ny,inner(s,s,-1),inner(-s,s,-1),inner(-s,s),inner(s,s));
            auto n=s>0?px:nx;
            quad(gable,n,inner(s,-s,-1),inner(s,s,-1),inner(s,s),inner(s,-s));
            tri(gable,n,inner(s,-s),inner(s,s),inner(s,0));
            Node a{-s,s,1,0},b{s,s,1,0},c{s,0,1,1},d{-s,0,1,1};
            quad(tiles,s>0?upY:downY,b,a,d,c);
            auto lower=[](Node p){return p.by(0,0,-.17f);};
            quad(soffit,s>0?underY:underMinusY,lower(a),lower(b),lower(c),lower(d));
            quad(fascia,s>0?py:ny,lower(b),lower(a),a,b);
            quad(fascia,n,lower(c),lower(b),b,c);
            quad(fascia,s>0?nx:px,lower(a),lower(d),d,a);
        }
        part=hearth;
        Node chimney{.36f,.12f,1,1};
        box(brick,chimney.by(-.25f,-.21f,-1.7f),chimney.by(.25f,.21f,.9f),false);
        part=full;
    }

    void mouldings(){
        detail=true;
        part=hearth;
        Node chimney{.36f,.12f,1,1};
        box(cap,chimney.by(-.31f,-.27f,.87f),chimney.by(.31f,.27f,.985f));
        box(cap,chimney.by(-.13f,-.13f,.98f),chimney.by(.13f,.13f,1.14f),false);
        part=full;
        box(cap,{-1,0,1,1,0,-.083f,-.085f},{1,0,1,1,0,.083f,.054f},false);
        for(float s:{-1.f,1.f}){
            Node left{-1,s,1,0},right{1,s,1,0};
            box(gutter,left.by(.025f,.045f*s-.065f,-.185f),right.by(-.025f,.045f*s+.065f,-.08f));
            Node pipe{s,s,1,0,-.55f*s,-.22f*s,0};
            Node low=pipe;low.h=-1;
            box(gutter,low.by(-.042f,-.045f,0),pipe.by(.042f,.045f,-.14f),false);
            box(gutter,pipe.by(-.042f,std::min(.27f*s,0.f)-.045f,-.19f),
                       pipe.by(.042f,std::max(.27f*s,0.f)+.045f,-.11f));
        }
        part=porch;
        Node door{0,-1,0,0};
        box(timber,door.by(-1.36f,-1.06f,2.29f),door.by(1.36f,.32f,2.45f));
        box(cap,door.by(-1.43f,-1.1f,2.45f),door.by(1.43f,.34f,2.52f));
        for(float s:{-1.f,1.f}){
            Node lower=door; lower.h=-1;
            box(timber,lower.by(s*1.14f-.065f,-.93f,0),door.by(s*1.14f+.065f,-.8f,2.31f),false);
        }
        Node low=door;low.h=-1;
        box(footing,low.by(-1.28f,-1.05f,0),door.by(1.28f,.33f,.175f),false);
        part=full;
    }
};
} // namespace

void Villages::create(const Gpu &gpu,const Terrain &field,Binding scene,const Image& shadow,
                      const Image& cloudShade,const Image& scatter,const Image& through,
                      std::span<const village::Structure> structures,const Image* cloudLayer){
    place(field);
    if(roofs.empty() && structures.empty())return;
    Pattern pattern;
    pattern.mass();
    ranges[0]={0,uint32_t(pattern.indices.size())};
    pattern.mouldings();
    ranges[1]={0,uint32_t(pattern.indices.size())};
    // Eight vertices of the light's receiver volume. The shader expands its
    // horizontal bounds by the projected length of the solar ray.
    pattern.indices.insert(pattern.indices.end(),{
        2,3,1, 2,1,0, 4,5,7, 4,7,6, 0,1,5, 0,5,4,
        1,3,7, 1,7,5, 3,2,6, 3,6,7, 2,0,4, 2,4,6
    });
    for(auto& extra:structures)extensions.push_back(pattern.extend(extra));
    if(pattern.indices.size()%2)pattern.indices.push_back(0);
    indexOffset=pattern.corners.size()*sizeof(Packed);
    geometry.upload(gpu,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                    pattern.corners.data(),indexOffset,pattern.indices.data(),
                    pattern.indices.size()*sizeof(uint16_t));
    VkDeviceSize alignment=gpu.properties.limits.minStorageBufferOffsetAlignment;
    stride=((roofs.size()+extensions.size())*sizeof(Instance)+alignment-1)&~(alignment-1);
    instances.create(gpu,stride*framesInFlight,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
    auto mesh=storage(geometry);
    mesh.buffer.range=indexOffset;
    point=gpu.nearest;
    useCloudLayer=cloudLayer!=nullptr;
    Binding clouds=slot(7,texture(cloudLayer?*cloudLayer:cloudShade,gpu.linear));
    shade.graphics(gpu,"villages_shadow.vert","villages_shadow.frag",
                   {VK_FORMAT_R16G16B16A16_SFLOAT,VK_FORMAT_UNDEFINED,VK_CULL_MODE_FRONT_BIT,false,true},
                   {scene,texture(shadow,point),storage(instances,stride),texture(shadow,gpu.repeat),
                    texture(cloudShade,gpu.repeat),texture(scatter,gpu.linear),clouds},sizeof(F4));
    surface.graphics(gpu,"villages.vert","villages.frag",{VK_FORMAT_R16G16B16A16_SFLOAT},
                     {scene,mesh,storage(instances,stride),texture(shadow,gpu.repeat),
                      texture(cloudShade,gpu.repeat),texture(scatter,gpu.linear),texture(through,gpu.linear),clouds},
                     sizeof(F4));
}

uint32_t Villages::draw(VkCommandBuffer cmd,uint32_t frame,const Camera& camera, Image& hdr,Image& depth) {
    if(roofs.empty() && extensions.empty())return 0;
    auto size=hdr.extent;
    auto visible=packVisible(camera,size,static_cast<char*>(instances.ptr)+frame*stride);
    if(!visible)return 0;
    F4 pixel{1.f/size.width,1.f/size.height,float(2.*std::tan(camera.verticalFov*.5)/size.height),float(useCloudLayer)};
    vkCmdBindIndexBuffer(cmd,geometry.handle,indexOffset,VK_INDEX_TYPE_UINT16);
    if(shadows){
        if(receivers[frame]!=depth.view){
            VkDescriptorImageInfo target{point,depth.view,sampled.layout};
            VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            write.dstSet=shade.sets[frame];
            write.dstBinding=1;
            write.descriptorCount=1;
            write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            write.pImageInfo=&target;
            vkUpdateDescriptorSets(shade.device,1,&write,0,nullptr);
            receivers[frame]=depth.view;
        }
        if(depth.use.layout!=sampled.layout)depth.transition(cmd,sampled);
        beginDrawing(cmd,&hdr,nullptr,false);
        shade.bind(cmd,frame,&pixel);
        for(auto& batch:batches)if(batch.count)
            vkCmdDrawIndexed(cmd,36,batch.count,ranges[1].count,0,batch.offset);
        for(size_t i=0;i<extensions.size();++i){
            auto& e=extensions[i];
            if(e.visible && e.dimension)
                vkCmdDrawIndexed(cmd,36,1,ranges[1].count,0,uint32_t(roofs.size()+i));
        }
        vkCmdEndRendering(cmd);
    }
    beginDrawing(cmd,&hdr,&depth,false);
    surface.bind(cmd,frame,&pixel);
    for(int lod=levels-1;lod>=0;--lod){
        if(auto count=batches[lod].count)
            vkCmdDrawIndexed(cmd,ranges[lod].count,count,ranges[lod].start,0,batches[lod].offset);
    }
    for(size_t i=0;i<extensions.size();++i){
        auto& e=extensions[i];
        if(e.visible)vkCmdDrawIndexed(cmd,e.indices.count,1,e.indices.start,e.firstVertex,uint32_t(roofs.size()+i));
    }
    vkCmdEndRendering(cmd);
    return visible;
}
} // namespace fly
