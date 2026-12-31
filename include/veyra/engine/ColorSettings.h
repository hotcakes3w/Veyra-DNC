#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <ios>
#include <istream>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
namespace veyra::engine {
// Lightroom-aligned colour grade (P1). Every field is neutral at its default
// value, and a default-constructed ColorSettings must leave the frame
// bit-identical: veyra_color_grade_tests asserts that identity path, and the
// graph keeps the stage disabled until something actually changes.
//
// Units follow the Lightroom controls the UI mirrors:
//   temperature/tint, contrast..saturation, mixer, grading, calibration: -100..100
//   exposure: EV (-5..5)     grading hue: 0..360     grading saturation: 0..100
//   exposureDay/exposureNight: EV (-5..5), added to `exposure` and blended by the
//   detected day/night factor (0 = night, 1 = day) computed by the graph at run time.
//   curve points: 0..1 normalised input/output
constexpr int kColorMixerBands=8;   // red, orange, yellow, green, aqua, blue, purple, magenta
constexpr int kColorCurveCount=5;   // RGB, red, green, blue, and the parametric helper
constexpr int kColorCurvePoints=8;
constexpr int kColorGradingZones=4; // shadows, midtones, highlights, global

struct ColorCurvePoint { float x=0,y=0; };
struct ColorCurve {
    // Two points are the identity ramp; extra points must stay sorted by x.
    std::array<ColorCurvePoint,kColorCurvePoints> points{};
    int count=2;
    ColorCurve(){points[0]={0,0};points[1]={1,1};}
    bool identity()const{
        return count==2&&points[0].x==0.0f&&points[0].y==0.0f&&points[1].x==1.0f&&points[1].y==1.0f;
    }
    void reset(){*this=ColorCurve{};}
    bool operator==(const ColorCurve& other)const{
        if(count!=other.count)return false;
        for(int i=0;i<count;++i)if(points[i].x!=other.points[i].x||points[i].y!=other.points[i].y)return false;
        return true;
    }
};
struct ColorGradingWheel {
    float hue=0,saturation=0,luminance=0;
    bool operator==(const ColorGradingWheel&)const=default;
};

struct ColorSettings {
    // Master switch (v4 plan): when false the colour stage does not exist at all
    // - no pass, no tables, no dispatch - so users who want the absolute lowest
    // latency pay nothing. Toggling it changes the graph shape (like NR/SR),
    // while changing the parameters below stays a live uniform update.
    bool enabled=false;
    // White balance: relative to the source metadata (capture has no as-shot WB,
    // so the UI must label these as relative values - plan section 5).
    float temperature=0,tint=0;
    // Light.
    float exposure=0,contrast=0,highlights=0,shadows=0,whites=0,blacks=0;
    // Presence. texture/clarity/dehaze are spatial and land in P2; they are part
    // of the model now so schema and UI do not need another format bump.
    float texture=0,clarity=0,dehaze=0,vibrance=0,saturation=0;
    // Tone curve: parametric regions plus five point curves (0 RGB, 1 R, 2 G, 3 B,
    // 4 reserved for the luminance helper used by the UI preview).
    float paramHighlights=0,paramLights=0,paramDarks=0,paramShadows=0;
    float splitHighlights=0,splitMidtones=0,splitShadows=0;
    std::array<ColorCurve,kColorCurveCount> curves{};
    // Colour mixer (HSL) and the black & white mixer.
    std::array<float,kColorMixerBands> mixerHue{};
    std::array<float,kColorMixerBands> mixerSaturation{};
    std::array<float,kColorMixerBands> mixerLuminance{};
    bool blackWhite=false;
    std::array<float,kColorMixerBands> blackWhiteMix{};
    // Colour grading: shadows, midtones, highlights, global.
    std::array<ColorGradingWheel,kColorGradingZones> grading{};
    float gradingBlending=50,gradingBalance=0;
    // Calibration.
    float calibrationShadowTint=0;
    std::array<float,3> calibrationHue{};
    std::array<float,3> calibrationSaturation{};
    // 3D LUT (.cube) reference, stored as the file *name* inside
    // runtime_local/luts - the export job runs in a separate process and
    // resolves the same folder, so an absolute path would be wrong there.
    // Fixed-size POD keeps EnhancementSettings trivially copyable for the
    // shared-memory export header (ExportJobManager static_assert).
    static constexpr int kLutNameChars=260;
    std::array<wchar_t,kLutNameChars> lutName{};
    float lutStrength=100;
    // Input space: 0 = Cineon log (default for creative LUTs), 1 = sRGB display
    // reference, 2 = PQ. The plan forbids silently applying a display-referred
    // LUT to HDR content, so the choice is explicit and logged.
    int lutInputSpace=0;
    // --- Day/night cycle (detected from the picture itself, no game access) ----
    // The detector lives in the pipeline; these are only the user's settings. The
    // factor `dayness` (0 night .. 1 day) is a run-time value and is NOT stored.
    static constexpr float kDayNightUncalibrated=-1000.0f;
    float exposureDay=0,exposureNight=0;          // EV added to `exposure`, blended by dayness
    int dayNightMode=0;                           // 0 automatic, 1 force day, 2 force night, 3 off (base values only)
    float dayNightSensitivity=50;                 // 0..100: width of the day<->night transition
    float dayNightSmoothing=8;                    // seconds (1..60): how slowly dayness follows
    float dayCalibration=kDayNightUncalibrated;   // detector feature measured at "this is day"
    float nightCalibration=kDayNightUncalibrated; // detector feature measured at "this is night"
    // Optional LUTs for each cycle, same rules as lutName. An empty slot falls back
    // to the neutral LUT (lutName); with no LUT at all the slot is a plain pass-through.
    std::array<wchar_t,kLutNameChars> lutDayName{},lutNightName{};
    // Day/night offsets of the other light and colour sliders, added to the base value and blended by dayness
    // exactly like exposureDay/exposureNight. Order: contrast, highlights, shadows, whites, blacks,
    // temperature, tint, vibrance, saturation (-100..100).
    static constexpr int kDayNightAdjustCount=9;
    std::array<float,kDayNightAdjustCount> dayAdjust{},nightAdjust{};
    // Per-section bypass (plan T3 "分组眼睛"): bit per colour page section -
    // 0 亮, 1 颜色, 2 曲线, 3 混色器, 4 颜色分级, 5 校准, 6 LUT. A bypassed section
    // is baked as neutral, so the user can A/B one group without losing its
    // numbers. Lives in the settings (not the UI) because it changes the pixels.
    uint32_t groupBypassMask=0;
    bool afterNr=false; // List placement. Node mode uses the actual connections.

    bool operator==(const ColorSettings&)const=default;
    // Neutral means "renders exactly like no grading at all", ignoring the
    // master switch: enabled+neutral must be a visual no-op (verified by test),
    // which lets the stage early-out instead of running an identity transform.
    bool neutral()const{
        auto copy=*this;
        copy.enabled=false;
        copy.afterNr=false;
        // Detector tuning alone changes no pixel: it must not wake the stage up.
        copy.dayNightMode=0;copy.dayNightSensitivity=50;copy.dayNightSmoothing=8;
        copy.dayCalibration=copy.nightCalibration=kDayNightUncalibrated;
        return copy==ColorSettings{};
    }

    // P1 knows only these two LUT spaces plus "no LUT"; anything else is a bug.
    static constexpr int kLutInputCineon=0,kLutInputSrgb=1,kLutInputPq=2;

    // LUT slots: 0 = neutral (valid for both cycles), 1 = day, 2 = night.
    const std::array<wchar_t,kLutNameChars>& lutSlot(int s)const{return s==1?lutDayName:s==2?lutNightName:lutName;}
    std::array<wchar_t,kLutNameChars>& lutSlot(int s){return s==1?lutDayName:s==2?lutNightName:lutName;}
    bool hasLutSlot(int s)const{return lutSlot(s)[0]!=0;}
    // hasLut()/lutNameString()/setLutName()/clearLut() keep their historical meaning:
    // they address the neutral LUT only. hasAnyLut() covers all three slots.
    bool hasLut()const{return hasLutSlot(0);}
    bool hasAnyLut()const{return hasLutSlot(0)||hasLutSlot(1)||hasLutSlot(2);}
    std::wstring lutSlotString(int s)const{return std::wstring(lutSlot(s).data());}
    std::wstring lutNameString()const{return lutSlotString(0);}
    // Rejects separators and drive letters: only a bare file name is accepted.
    static bool validLutFileName(std::wstring_view name){
        return name.size()<kLutNameChars&&name.find_first_of(L"\\/:*?\"<>|")==std::wstring_view::npos;
    }
    bool setLutSlot(int s,std::wstring_view name){
        if(s<0||s>2||!validLutFileName(name))return false;
        auto& slot=lutSlot(s);
        slot.fill(0);
        for(std::size_t i=0;i<name.size();++i)slot[i]=name[i];
        return true;
    }
    bool setLutName(std::wstring_view name){return setLutSlot(0,name);}
    void clearLutSlot(int s){if(s>=0&&s<=2)lutSlot(s).fill(0);}
    void clearLut(){clearLutSlot(0);}
    void clearAllLuts(){for(int s=0;s<3;++s)clearLutSlot(s);}

    // Day/night helpers. `dayness` is 0 (night) .. 1 (day) and is a run-time value.
    float dayNightEv(float dayness)const{return exposureNight+(exposureDay-exposureNight)*dayness;}
    // Folds the day/night exposure into `exposure` (clamped to the documented range) and zeroes
    // the pair, so the baked grade only ever sees one plain exposure value.
    // Folds EVERY day/night offset (exposure and the nine sliders) into the base values and zeroes them, so the
    // baked grade only ever sees plain values. With the detection switched off (mode 3) the offsets are dropped.
    void foldDayNight(float dayness){
        if(dayNightMode!=3){
            exposure=std::clamp(exposure+dayNightEv(dayness),-5.0f,5.0f);
            float* base[kDayNightAdjustCount]={&contrast,&highlights,&shadows,&whites,&blacks,&temperature,&tint,&vibrance,&saturation};
            for(int i=0;i<kDayNightAdjustCount;++i){
                const auto k=std::size_t(i);
                *base[i]=std::clamp(*base[i]+nightAdjust[k]+(dayAdjust[k]-nightAdjust[k])*dayness,-100.0f,100.0f);
            }
        }
        exposureDay=exposureNight=0.0f;dayAdjust.fill(0.0f);nightAdjust.fill(0.0f);
    }
    void foldDayNightExposure(float dayness){foldDayNight(dayness);}   // historical name, same behaviour
    // The factor the colour stage uses: 1 day / 0 night when forced, the detector's value in automatic mode,
    // -1 when the detection is off ("use the global values and the global LUT only").
    float effectiveDayness(float detected)const{return dayNightMode==3?-1.0f:dayNightMode==1?1.0f:dayNightMode==2?0.0f:detected;}
    // True when a day/night offset can change the baked grade (so a change of the factor needs a re-bake).
    bool usesDayNightAdjust()const{
        if(exposureDay!=0.0f||exposureNight!=0.0f)return true;
        for(int i=0;i<kDayNightAdjustCount;++i)if(dayAdjust[std::size_t(i)]!=0.0f||nightAdjust[std::size_t(i)]!=0.0f)return true;
        return false;
    }
    // Back to the defaults of every day/night field (settings only; the run-time factor is not stored).
    void clearDayNight(){
        exposureDay=exposureNight=0.0f;dayNightMode=0;dayNightSensitivity=50.0f;dayNightSmoothing=8.0f;
        dayCalibration=nightCalibration=kDayNightUncalibrated;lutDayName.fill(0);lutNightName.fill(0);
        dayAdjust.fill(0.0f);nightAdjust.fill(0.0f);
    }
    // True when any day/night setting differs from its default: decides whether a stored
    // preset/look needs the extended file layout (and therefore a newer file version).
    bool usesDayNight()const{
        const ColorSettings d;
        return exposureDay!=d.exposureDay||exposureNight!=d.exposureNight||dayNightMode!=d.dayNightMode||
               dayNightSensitivity!=d.dayNightSensitivity||dayNightSmoothing!=d.dayNightSmoothing||
               dayCalibration!=d.dayCalibration||nightCalibration!=d.nightCalibration||hasLutSlot(1)||hasLutSlot(2)||
               dayAdjust!=d.dayAdjust||nightAdjust!=d.nightAdjust;
    }

    std::string validate()const{
        const auto unit=[](float v){return std::isfinite(v)&&v>=-100.0f&&v<=100.0f;};
        for(float v:{temperature,tint,contrast,highlights,shadows,whites,blacks,texture,clarity,dehaze,vibrance,saturation,
                     paramHighlights,paramLights,paramDarks,paramShadows,splitHighlights,splitMidtones,splitShadows,
                     gradingBalance,calibrationShadowTint})if(!unit(v))return "colour slider out of range";
        for(float v:{exposure})if(!std::isfinite(v)||v<-5.0f||v>5.0f)return "colour exposure out of range";
        for(float v:mixerHue)if(!unit(v))return "mixer hue out of range";
        for(float v:mixerSaturation)if(!unit(v))return "mixer saturation out of range";
        for(float v:mixerLuminance)if(!unit(v))return "mixer luminance out of range";
        for(float v:blackWhiteMix)if(!unit(v))return "black and white mix out of range";
        for(float v:calibrationHue)if(!unit(v))return "calibration hue out of range";
        for(float v:calibrationSaturation)if(!unit(v))return "calibration saturation out of range";
        for(const auto& wheel:grading){
            if(!std::isfinite(wheel.hue)||wheel.hue<0||wheel.hue>360)return "grading hue out of range";
            if(!std::isfinite(wheel.saturation)||wheel.saturation<0||wheel.saturation>100)return "grading saturation out of range";
            if(!unit(wheel.luminance))return "grading luminance out of range";
        }
        if(!std::isfinite(gradingBlending)||gradingBlending<0||gradingBlending>100)return "grading blending out of range";
        for(const auto& curve:curves){
            if(curve.count<2||curve.count>kColorCurvePoints)return "colour curve point count out of range";
            for(int i=0;i<curve.count;++i){
                const auto& p=curve.points[i];
                if(!std::isfinite(p.x)||!std::isfinite(p.y)||p.x<0||p.x>1||p.y<0||p.y>1)return "colour curve point out of range";
                if(i>0&&p.x<=curve.points[i-1].x)return "colour curve points must be sorted by x";
            }
        }
        if(!std::isfinite(lutStrength)||lutStrength<0||lutStrength>100)return "lut strength out of range";
        if(lutInputSpace<kLutInputCineon||lutInputSpace>kLutInputPq)return "lut input space out of range";
        if(lutName.back()!=0)return "lut name missing terminator";
        for(wchar_t c:lutName){if(c==0)break;if(c<32||c==L'\\'||c==L'/'||c==L':')return "lut name contains invalid characters";}
        for(float v:{exposureDay,exposureNight})if(!std::isfinite(v)||v<-5.0f||v>5.0f)return "day/night exposure out of range";
        if(dayNightMode<0||dayNightMode>3)return "day/night mode out of range";
        for(float v:dayAdjust)if(!unit(v))return "day adjustment out of range";
        for(float v:nightAdjust)if(!unit(v))return "night adjustment out of range";
        if(!std::isfinite(dayNightSensitivity)||dayNightSensitivity<0||dayNightSensitivity>100)return "day/night sensitivity out of range";
        if(!std::isfinite(dayNightSmoothing)||dayNightSmoothing<1||dayNightSmoothing>60)return "day/night smoothing out of range";
        if(!std::isfinite(dayCalibration)||!std::isfinite(nightCalibration))return "day/night calibration invalid";
        for(int s=1;s<3;++s){
            const auto& slot=lutSlot(s);
            if(slot.back()!=0)return "lut name missing terminator";
            for(wchar_t c:slot){if(c==0)break;if(c<32||c==L'\\'||c==L'/'||c==L':')return "lut name contains invalid characters";}
        }
        return {};
    }
};

// ---------------------------------------------------------------------------------------------
// Day/night persistence WITHOUT a new file version.
// Every store (PresetStore, PresetLibrary, session, ColorLookStore) already writes the colour block
// through writeColorSettings() and keeps the LUT reference as one quoted UTF-8 token. The day/night
// settings ride in that token behind a tag: "neutral.cube|dn1|ed=..|en=..|m=..|s=..|sm=..|dc=..|nc=..|d=..|n=..".
// '|' can never occur in a LUT file name (ColorSettings::validLutFileName rejects it), so the split is
// unambiguous; the token is only extended when a day/night setting is in use, so every file that does
// not use the feature stays byte-identical to what older builds wrote, and the reader strips the tag
// before the caller sees the LUT name. Unknown keys are ignored (forward compatible).
// ---------------------------------------------------------------------------------------------
namespace detail {
inline std::string utf8FromWide(const wchar_t* w){
    std::string out;
    for(std::size_t i=0;w[i];++i){
        std::uint32_t cp=std::uint32_t(w[i]);
        if constexpr(sizeof(wchar_t)==2){
            if(cp>=0xD800&&cp<0xDC00&&w[i+1]>=0xDC00&&w[i+1]<0xE000){cp=0x10000+((cp-0xD800)<<10)+(std::uint32_t(w[i+1])-0xDC00);++i;}
        }
        if(cp<0x80)out+=char(cp);
        else if(cp<0x800){out+=char(0xC0|(cp>>6));out+=char(0x80|(cp&0x3F));}
        else if(cp<0x10000){out+=char(0xE0|(cp>>12));out+=char(0x80|((cp>>6)&0x3F));out+=char(0x80|(cp&0x3F));}
        else{out+=char(0xF0|(cp>>18));out+=char(0x80|((cp>>12)&0x3F));out+=char(0x80|((cp>>6)&0x3F));out+=char(0x80|(cp&0x3F));}
    }
    return out;
}
inline bool wideFromUtf8(std::string_view in,std::wstring& out){
    out.clear();
    for(std::size_t i=0;i<in.size();){
        const auto b=std::uint8_t(in[i]);
        std::uint32_t cp=0;std::size_t n=0;
        if(b<0x80){cp=b;n=1;}
        else if((b&0xE0)==0xC0){cp=b&0x1F;n=2;}
        else if((b&0xF0)==0xE0){cp=b&0x0F;n=3;}
        else if((b&0xF8)==0xF0){cp=b&0x07;n=4;}
        else return false;
        if(i+n>in.size())return false;
        for(std::size_t k=1;k<n;++k){const auto c=std::uint8_t(in[i+k]);if((c&0xC0)!=0x80)return false;cp=(cp<<6)|(c&0x3F);}
        if((n==2&&cp<0x80)||(n==3&&cp<0x800)||(n==4&&cp<0x10000)||cp>0x10FFFF||(cp>=0xD800&&cp<0xE000))return false;
        if constexpr(sizeof(wchar_t)==2){
            if(cp>=0x10000){cp-=0x10000;out+=wchar_t(0xD800+(cp>>10));out+=wchar_t(0xDC00+(cp&0x3FF));}
            else out+=wchar_t(cp);
        }else out+=wchar_t(cp);
        i+=n;
    }
    return true;
}
inline std::string dayNightPayload(const ColorSettings& c){
    if(!c.usesDayNight())return {};
    std::ostringstream o;o.imbue(std::locale::classic());o<<std::setprecision(std::numeric_limits<float>::max_digits10);
    o<<"|dn1|ed="<<c.exposureDay<<"|en="<<c.exposureNight<<"|m="<<c.dayNightMode<<"|s="<<c.dayNightSensitivity
     <<"|sm="<<c.dayNightSmoothing<<"|dc="<<c.dayCalibration<<"|nc="<<c.nightCalibration;
    const auto list=[&](const char* key,const std::array<float,ColorSettings::kDayNightAdjustCount>& v){
        bool any=false;for(float x:v)any=any||x!=0.0f;
        if(!any)return;
        o<<'|'<<key<<'=';
        for(std::size_t i=0;i<v.size();++i)o<<(i?",":"")<<v[i];
    };
    list("da",c.dayAdjust);list("na",c.nightAdjust);
    if(c.hasLutSlot(1))o<<"|d="<<utf8FromWide(c.lutDayName.data());
    if(c.hasLutSlot(2))o<<"|n="<<utf8FromWide(c.lutNightName.data());
    return o.str();
}
// Resets the day/night fields, then fills them from the tag if present. Removes the tag from `lutPath`.
// Returns false only for a tag that is present but malformed.
inline bool extractDayNight(ColorSettings& c,std::string& lutPath){
    c.clearDayNight();
    const auto pos=lutPath.find("|dn1|");
    if(pos==std::string::npos)return true;
    const std::string payload=lutPath.substr(pos+5);
    lutPath.resize(pos);
    const auto number=[](const std::string& text,float& out){
        std::istringstream in(text);in.imbue(std::locale::classic());
        in>>out;return !in.fail()&&in.eof();
    };
    std::size_t at=0;
    while(at<=payload.size()){
        auto end=payload.find('|',at);if(end==std::string::npos)end=payload.size();
        const std::string token=payload.substr(at,end-at);at=end+1;
        if(token.empty())continue;
        const auto eq=token.find('=');if(eq==std::string::npos)return false;
        const std::string key=token.substr(0,eq),value=token.substr(eq+1);
        float f=0;
        if(key=="ed"){if(!number(value,c.exposureDay))return false;}
        else if(key=="en"){if(!number(value,c.exposureNight))return false;}
        else if(key=="m"){if(!number(value,f)||f<0||f>3||f!=float(int(f)))return false;c.dayNightMode=int(f);}
        else if(key=="s"){if(!number(value,c.dayNightSensitivity))return false;}
        else if(key=="sm"){if(!number(value,c.dayNightSmoothing))return false;}
        else if(key=="dc"){if(!number(value,c.dayCalibration))return false;}
        else if(key=="nc"){if(!number(value,c.nightCalibration))return false;}
        else if(key=="da"||key=="na"){
            auto& dst=key=="da"?c.dayAdjust:c.nightAdjust;
            std::size_t at2=0,n2=0;
            while(at2<=value.size()&&n2<dst.size()){
                auto end2=value.find(',',at2);if(end2==std::string::npos)end2=value.size();
                if(!number(value.substr(at2,end2-at2),dst[n2]))return false;
                ++n2;at2=end2+1;
                if(end2==value.size())break;
            }
            if(n2!=dst.size())return false;
        }
        else if(key=="d"||key=="n"){
            std::wstring wide;
            if(!wideFromUtf8(value,wide)||!c.setLutSlot(key=="d"?1:2,wide))return false;
        }
    }
    return true;
}
} // namespace detail

// PresetStore schema v19: one appended block per entry. The field order is part
// of the on-disk format - never reorder without a new version. The stream is
// narrow UTF-8 (PresetStore owns the wide/UTF-8 conversion of lutPath) so this
// header stays free of platform includes.
inline void writeColorSettings(std::ostream& out,const ColorSettings& c,const std::string& lutPathUtf8,bool placement=false){
    out<<(c.enabled?1:0)<<' '<<c.temperature<<' '<<c.tint<<' '<<c.exposure<<' '<<c.contrast<<' '<<c.highlights<<' '<<c.shadows<<' '<<c.whites<<' '<<c.blacks<<' '
       <<c.texture<<' '<<c.clarity<<' '<<c.dehaze<<' '<<c.vibrance<<' '<<c.saturation<<' '
       <<c.paramHighlights<<' '<<c.paramLights<<' '<<c.paramDarks<<' '<<c.paramShadows<<' '
       <<c.splitHighlights<<' '<<c.splitMidtones<<' '<<c.splitShadows<<' '
       <<(c.blackWhite?1:0)<<' '<<c.gradingBlending<<' '<<c.gradingBalance<<' '<<c.calibrationShadowTint<<' '
       <<c.lutStrength<<' '<<c.lutInputSpace<<' '<<std::quoted(lutPathUtf8+detail::dayNightPayload(c));
    // v19 keeps the per-section bypass after the LUT reference, so v18 files stay
    // readable (they simply have no mask) and the curves keep their positions.
    out<<' '<<c.groupBypassMask;
    for(const auto& curve:c.curves){
        out<<' '<<curve.count;
        for(int i=0;i<curve.count;++i)out<<' '<<curve.points[std::size_t(i)].x<<' '<<curve.points[std::size_t(i)].y;
    }
    for(float v:c.mixerHue)out<<' '<<v;
    for(float v:c.mixerSaturation)out<<' '<<v;
    for(float v:c.mixerLuminance)out<<' '<<v;
    for(float v:c.blackWhiteMix)out<<' '<<v;
    for(const auto& wheel:c.grading)out<<' '<<wheel.hue<<' '<<wheel.saturation<<' '<<wheel.luminance;
    for(float v:c.calibrationHue)out<<' '<<v;
    for(float v:c.calibrationSaturation)out<<' '<<v;
    if(placement)out<<' '<<int(c.afterNr);
}
// `schemaVersion` is the *file* version: v18 files stop after the LUT reference,
// v19 adds the per-section bypass mask. Callers pass their file's version so old
// presets keep loading. The day/night settings (see detail::dayNightPayload) are taken
// out of the LUT token here, so callers keep receiving a plain LUT file name.
inline bool readColorSettings(std::istream& in,ColorSettings& c,std::string& lutPathUtf8,int schemaVersion=19,bool placement=false){
    int blackWhite=0,enabled=0;
    if(!(in>>enabled>>c.temperature>>c.tint>>c.exposure>>c.contrast>>c.highlights>>c.shadows>>c.whites>>c.blacks
        >>c.texture>>c.clarity>>c.dehaze>>c.vibrance>>c.saturation
        >>c.paramHighlights>>c.paramLights>>c.paramDarks>>c.paramShadows
        >>c.splitHighlights>>c.splitMidtones>>c.splitShadows
        >>blackWhite>>c.gradingBlending>>c.gradingBalance>>c.calibrationShadowTint
        >>c.lutStrength>>c.lutInputSpace>>std::quoted(lutPathUtf8))||(blackWhite!=0&&blackWhite!=1)||(enabled!=0&&enabled!=1))return false;
    c.enabled=enabled!=0;
    c.blackWhite=blackWhite!=0;
    if(!detail::extractDayNight(c,lutPathUtf8))return false;
    if(schemaVersion>=19&&!(in>>c.groupBypassMask))return false;
    for(auto& curve:c.curves){
        if(!(in>>curve.count))return false;
        for(int i=0;i<curve.count&&i<kColorCurvePoints;++i)if(!(in>>curve.points[std::size_t(i)].x>>curve.points[std::size_t(i)].y))return false;
    }
    for(float& v:c.mixerHue)if(!(in>>v))return false;
    for(float& v:c.mixerSaturation)if(!(in>>v))return false;
    for(float& v:c.mixerLuminance)if(!(in>>v))return false;
    for(float& v:c.blackWhiteMix)if(!(in>>v))return false;
    for(auto& wheel:c.grading)if(!(in>>wheel.hue>>wheel.saturation>>wheel.luminance))return false;
    for(float& v:c.calibrationHue)if(!(in>>v))return false;
    for(float& v:c.calibrationSaturation)if(!(in>>v))return false;
    if(placement){int after=0;if(!(in>>after)||after<0||after>1)return false;c.afterNr=after!=0;}
    return c.validate().empty();
}
} // namespace veyra::engine
