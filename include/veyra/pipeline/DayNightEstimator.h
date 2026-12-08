#pragma once
// Day/night detector working only from the picture (the console is behind a capture card).
//
// Input: a small linear-light thumbnail of the SOURCE frame, taken BEFORE any grading (so the
// user's exposure/LUT cannot feed back into the measurement). Output: `dayness`, a smooth factor
// 0 (night) .. 1 (day) that the colour stage uses to fade exposure and LUTs.
//
// Robustness rules: measurement on the top band (sky) only, 1 Hz samples, median over ~20 s, freeze
// on black frames and scene cuts, hysteresis, exponential smoothing driven by media time (so an
// export that runs faster than real time reproduces the live behaviour).
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <cstddef>
#include <deque>
#include <vector>
namespace veyra::pipeline {

struct DayNightStats {
    float topLogLuma=-8.0f;     // log2 of the mean linear luma of the top band
    float topP90Luma=0.0f;      // 90th percentile luma of the top band
    float frameMeanLuma=0.0f;   // mean luma of the whole frame
    float frameDelta=0.0f;      // mean |luma - previous thumbnail luma|
    bool black=false;           // nothing but black pixels: loading screen, pause, fade
};

// Turns a small thumbnail of the SOURCE frame into DayNightStats.
//  * analyzeLuma8(): the 64x36 8-bit luma sample the graph already takes before any grade (code values,
//    limited range assumed: 16 = black, 235 = white, gamma ~2.2 to get back to linear light).
//  * analyze(): an RGBA float thumbnail already in linear light (1.0 = SDR reference white).
class DayNightAnalyzer {
public:
    static constexpr float kTopBand=0.30f;
    DayNightStats analyzeLuma8(const uint8_t* y,unsigned w,unsigned h){
        if(!y||w<4||h<4)return {};
        static const std::array<float,256> table=[]{
            std::array<float,256> t{};
            for(int c=0;c<256;++c)t[std::size_t(c)]=std::pow(std::clamp((float(c)-16.0f)/219.0f,0.0f,1.0f),2.2f);
            return t;
        }();
        const std::size_t n=std::size_t(w)*h;
        luma_.resize(n);
        std::uint8_t brightest=0;
        for(std::size_t i=0;i<n;++i){luma_[i]=table[y[i]];brightest=std::max(brightest,y[i]);}
        auto stats=finish(w,h);
        // A dark night scene still holds a few lit pixels (lamps, HUD); a frame whose brightest pixel is
        // within a few codes of limited-range black is a black frame, not a night.
        stats.black=brightest<=24;
        return stats;
    }
    DayNightStats analyze(const float* rgba,unsigned w,unsigned h){
        if(!rgba||w<4||h<4)return {};
        const std::size_t n=std::size_t(w)*h;
        luma_.resize(n);
        for(std::size_t i=0;i<n;++i){
            const float l=0.2126f*rgba[i*4]+0.7152f*rgba[i*4+1]+0.0722f*rgba[i*4+2];
            luma_[i]=std::isfinite(l)?std::max(l,0.0f):0.0f;
        }
        auto stats=finish(w,h);
        stats.black=*std::max_element(luma_.begin(),luma_.end())<0.0005f;
        return stats;
    }
    void reset(){prev_.clear();}
private:
    DayNightStats finish(unsigned w,unsigned h){
        DayNightStats s;
        const std::size_t n=luma_.size();
        double sum=0;for(float v:luma_)sum+=v;
        s.frameMeanLuma=float(sum/double(n));
        const unsigned rows=std::max(1u,unsigned(std::ceil(float(h)*kTopBand)));
        top_.assign(luma_.begin(),luma_.begin()+std::ptrdiff_t(std::size_t(rows)*w));
        double topSum=0;for(float v:top_)topSum+=v;
        s.topLogLuma=std::log2(float(topSum/double(top_.size()))+1e-4f);
        const std::size_t k=std::min(top_.size()-1,std::size_t(float(top_.size())*0.9f));
        std::nth_element(top_.begin(),top_.begin()+std::ptrdiff_t(k),top_.end());
        s.topP90Luma=top_[k];
        if(prev_.size()==n){
            double d=0;for(std::size_t i=0;i<n;++i)d+=std::fabs(luma_[i]-prev_[i]);
            s.frameDelta=float(d/double(n));
        }
        prev_=luma_;
        return s;
    }
    std::vector<float> luma_,top_,prev_;
};

class DayNightEstimator {
public:
    struct Params {
        int mode=0;                 // 0 automatic, 1 force day, 2 force night
        float sensitivity=50.0f;    // 0..100, width of the transition zone
        float smoothingSec=8.0f;    // 1..60
        float dayRef=-1000.0f;      // calibrated feature at "day" / "night"; -1000 = uncalibrated
        float nightRef=-1000.0f;
    };
    // Priors used until the user calibrates (log2 of mean top-band linear luma, 1.0 = white):
    // bright sky ~ 0.2 -> -2.3, night sky ~ 0.01 -> -6.6. Calibration replaces them.
    static constexpr float kDefaultDay=-2.5f,kDefaultNight=-6.0f,kUncalibrated=-1000.0f;

    static float feature(const DayNightStats& s){
        return 0.7f*s.topLogLuma+0.3f*std::log2(s.topP90Luma+1e-4f);
    }
    // Call every analysed frame. `dt` = media/real seconds since the previous call.
    // The detector keeps measuring in the forced modes (1 day, 2 night), so switching back to automatic starts
    // from an up-to-date verdict and "Calibrate" works whatever the mode; mode 3 (off) measures nothing.
    float update(const DayNightStats& s,double dt,const Params& p){
        if(p.mode==3)return dayness_;
        const float measured=measure(s,dt,p);
        return dayness_=p.mode==1?1.0f:p.mode==2?0.0f:measured;
    }
    float dayness()const{return dayness_;}
    // Smoothed detector feature, what "Calibrate = day/night" stores. NaN-free (0 before the first verdict).
    float currentFeature()const{return seeded_?median_:0.0f;}
    bool hasVerdict()const{return seeded_;}
    void reset(float initial=1.0f){*this=DayNightEstimator{};dayness_=auto_=initial;}
private:
    float measure(const DayNightStats& s,double dt,const Params& p){
        if(!(dt>0.0)||dt>5.0)dt=std::clamp(dt,0.0,5.0);
        const bool black=s.black;
        const bool cut=s.frameDelta>0.25f;
        if(black||cut)freeze_=1.5;
        if(freeze_>0.0){freeze_-=dt;acc_=0;n_=0;accT_=0;return auto_;}

        acc_+=feature(s);++n_;accT_+=dt;
        if(accT_>=1.0){
            hist_.push_back(float(acc_/double(n_)));
            if(hist_.size()>20)hist_.pop_front();
            acc_=0;n_=0;accT_=0;
        }
        if(hist_.size()<3)return auto_;      // not enough evidence yet

        std::vector<float> v(hist_.begin(),hist_.end());
        std::nth_element(v.begin(),v.begin()+std::ptrdiff_t(v.size()/2),v.end());
        median_=v[v.size()/2];

        const float night=p.nightRef>kUncalibrated+1.0f?p.nightRef:kDefaultNight;
        const float day=p.dayRef>kUncalibrated+1.0f?p.dayRef:kDefaultDay;
        const float span=std::max(std::fabs(day-night),0.5f);
        const float t=std::clamp((median_-night)/(day>=night?span:-span),0.0f,1.0f);
        // Sensitivity 0 = wide, soft transition; 100 = narrow, decisive one (default 50 = 0.25).
        const float w=0.40f-0.30f*std::clamp(p.sensitivity,0.0f,100.0f)/100.0f;
        float target=std::clamp((t-(0.5f-w))/(2.0f*w),0.0f,1.0f);
        if(std::fabs(target-auto_)<0.03f&&target>0.0f&&target<1.0f)target=auto_;   // dead zone
        if(!seeded_){auto_=target;seeded_=true;return auto_;}                       // first verdict is immediate
        const float a=1.0f-std::exp(-float(dt)/std::max(p.smoothingSec,0.1f));
        auto_+=(target-auto_)*a;
        return auto_;
    }
    float dayness_=1.0f,auto_=1.0f,median_=0.0f;
    bool seeded_=false;
    double freeze_=0,acc_=0,accT_=0;int n_=0;
    std::deque<float> hist_;
};
} // namespace veyra::pipeline
