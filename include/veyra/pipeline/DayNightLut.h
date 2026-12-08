#pragma once
// Day/night LUT set: the neutral LUT (valid for both cycles) plus an optional LUT per cycle.
//
// The colour stage samples ONE 3D texture (t11, shared by every ingest shader), so the day/night
// fade is done on the CPU: the two cubes are mixed into a single cube and the *contents* of the
// existing texture are rewritten through the existing per-frame LUT upload. No new descriptor, no
// root-signature change, no queue drain. Mixing only happens while the factor moves.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>
#include "veyra/engine/ColorLut.h"
#include "veyra/engine/ColorSettings.h"
namespace veyra::pipeline {

// std::atomic<float> that stays copyable, so owners of it keep their copy/move semantics.
struct RelaxedFloat {
    std::atomic<float> v{1.0f};
    RelaxedFloat()=default;
    RelaxedFloat(const RelaxedFloat& o):v(o.v.load(std::memory_order_relaxed)){}
    RelaxedFloat& operator=(const RelaxedFloat& o){v.store(o.v.load(std::memory_order_relaxed),std::memory_order_relaxed);return *this;}
    void store(float x){v.store(x,std::memory_order_relaxed);}
    float load()const{return v.load(std::memory_order_relaxed);}
};

// Identity cube in the .cube layout (red index varies fastest).
inline std::vector<float> identityLutCube(unsigned n){
    std::vector<float> v(std::size_t(n)*n*n*3);
    const float s=n>1?1.0f/float(n-1):0.0f;
    for(unsigned z=0;z<n;++z)for(unsigned y=0;y<n;++y)for(unsigned x=0;x<n;++x){
        const std::size_t i=((std::size_t(z)*n+y)*n+x)*3;
        v[i]=float(x)*s;v[i+1]=float(y)*s;v[i+2]=float(z)*s;
    }
    return v;
}
// Trilinear resample of a cube from `from` to `to` lattice points per axis.
inline std::vector<float> resampleLutCube(const std::vector<float>& src,unsigned from,unsigned to){
    if(from==to)return src;
    std::vector<float> out(std::size_t(to)*to*to*3);
    const float scale=to>1?float(from-1)/float(to-1):0.0f;
    auto at=[&](unsigned x,unsigned y,unsigned z,unsigned c){return src[((std::size_t(z)*from+y)*from+x)*3+c];};
    for(unsigned z=0;z<to;++z)for(unsigned y=0;y<to;++y)for(unsigned x=0;x<to;++x){
        const float fx=float(x)*scale,fy=float(y)*scale,fz=float(z)*scale;
        const unsigned x0=std::min(unsigned(fx),from-1),y0=std::min(unsigned(fy),from-1),z0=std::min(unsigned(fz),from-1);
        const unsigned x1=std::min(x0+1,from-1),y1=std::min(y0+1,from-1),z1=std::min(z0+1,from-1);
        const float tx=fx-float(x0),ty=fy-float(y0),tz=fz-float(z0);
        for(unsigned c=0;c<3;++c){
            const float c00=at(x0,y0,z0,c)*(1-tx)+at(x1,y0,z0,c)*tx,c10=at(x0,y1,z0,c)*(1-tx)+at(x1,y1,z0,c)*tx;
            const float c01=at(x0,y0,z1,c)*(1-tx)+at(x1,y0,z1,c)*tx,c11=at(x0,y1,z1,c)*(1-tx)+at(x1,y1,z1,c)*tx;
            out[((std::size_t(z)*to+y)*to+x)*3+c]=(c00*(1-ty)+c10*ty)*(1-tz)+(c01*(1-ty)+c11*ty)*tz;
        }
    }
    return out;
}

class DayNightLutSet {
public:
    // Any pointer may be null (slot not set). Rules: a missing day/night LUT falls back to the
    // neutral one; with no neutral LUT either, that side is a pass-through (identity) cube.
    bool build(const engine::ColorLutData* neutral,const engine::ColorLutData* day,const engine::ColorLutData* night){
        *this=DayNightLutSet{};
        if(!neutral&&!day&&!night)return false;
        for(const auto* c:{neutral,day,night})if(c&&!c->valid())return false;
        const auto* dayC=day?day:neutral;
        const auto* nightC=night?night:neutral;
        blended_=day||night;
        if(!blended_){
            size_=unsigned(neutral->size);night_=neutral->rgb;
            return true;
        }
        unsigned n=2;
        for(const auto* c:{dayC,nightC,neutral})if(c)n=std::max(n,unsigned(c->size));
        auto cubeOf=[&](const engine::ColorLutData* c){return c?resampleLutCube(c->rgb,unsigned(c->size),n):identityLutCube(n);};
        day_=cubeOf(dayC);night_=cubeOf(nightC);neutral_=cubeOf(neutral);size_=n;
        return true;
    }
    bool valid()const{return size_>=2;}
    bool blended()const{return blended_;}   // false: one fixed cube, nothing to fade
    unsigned size()const{return size_;}
    // out = night*(1-d) + day*d  (d clamped to 0..1). A negative `dayness` (detection off) gives the neutral
    // ("Global") cube alone. Resizes `out`.
    void mix(float dayness,std::vector<float>& out)const{
        if(!blended_){out=night_;return;}
        if(dayness<0.0f){out=neutral_;return;}
        const float d=std::clamp(dayness,0.0f,1.0f),a=1.0f-d;
        out.resize(night_.size());
        for(std::size_t i=0;i<night_.size();++i)out[i]=night_[i]*a+day_[i]*d;
    }
private:
    unsigned size_=0;
    bool blended_=false;
    std::vector<float> night_,day_,neutral_;   // when !blended_, night_ holds the single cube
};

// Resolves the (up to) three LUT names of `s` through `store` (engine::ColorLutStore or any type with
// bool resolve(const std::wstring&,ColorLutData&)const). Any referenced LUT that fails to resolve fails
// the whole set, like a single missing LUT did before.
template<class Store>
bool loadDayNightLuts(const Store& store,const engine::ColorSettings& s,DayNightLutSet& out){
    engine::ColorLutData cube[3];
    bool present[3]{};
    for(int slot=0;slot<3;++slot){
        if(!s.hasLutSlot(slot))continue;
        if(!store.resolve(s.lutSlotString(slot),cube[slot])||!cube[slot].valid())return false;
        present[slot]=true;
    }
    return out.build(present[0]?&cube[0]:nullptr,present[1]?&cube[1]:nullptr,present[2]?&cube[2]:nullptr);
}
} // namespace veyra::pipeline
