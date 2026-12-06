#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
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
    int dayNightMode=0;                           // 0 automatic, 1 force day, 2 force night
    float dayNightSensitivity=50;                 // 0..100: width of the day<->night transition
    float dayNightSmoothing=8;                    // seconds (1..60): how slowly dayness follows
    float dayCalibration=kDayNightUncalibrated;   // detector feature measured at "this is day"
    float nightCalibration=kDayNightUncalibrated; // detector feature measured at "this is night"
    // Optional LUTs for each cycle, same rules as lutName. An empty slot falls back
    // to the neutral LUT (lutName); with no LUT at all the slot is a plain pass-through.
    std::array<wchar_t,kLutNameChars> lutDayName{},lutNightName{};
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
    void foldDayNightExposure(float dayness){
        exposure=std::clamp(exposure+dayNightEv(dayness),-5.0f,5.0f);
        exposureDay=exposureNight=0.0f;
    }
    // True when any day/night setting differs from its default: decides whether a stored
    // preset/look needs the extended file layout (and therefore a newer file version).
    bool usesDayNight()const{
        const ColorSettings d;
        return exposureDay!=d.exposureDay||exposureNight!=d.exposureNight||dayNightMode!=d.dayNightMode||
               dayNightSensitivity!=d.dayNightSensitivity||dayNightSmoothing!=d.dayNightSmoothing||
               dayCalibration!=d.dayCalibration||nightCalibration!=d.nightCalibration||hasLutSlot(1)||hasLutSlot(2);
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
        if(dayNightMode<0||dayNightMode>2)return "day/night mode out of range";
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

// PresetStore schema v19 (plus the optional day/night block, see below): one appended block per entry. The field order is part
// of the on-disk format - never reorder without a new version. The stream is
// narrow UTF-8 (PresetStore owns the wide/UTF-8 conversion of lutPath) so this
// header stays free of platform includes.
// Day/night block: pass non-null lutDayUtf8 AND lutNightUtf8 to append it (after the
// placement flag). Callers that pass nothing keep writing the exact v19 layout, so an
// unchanged caller never produces a file an older reader cannot parse.
inline void writeColorSettings(std::ostream& out,const ColorSettings& c,const std::string& lutPathUtf8,bool placement=false,
                               const std::string* lutDayUtf8=nullptr,const std::string* lutNightUtf8=nullptr){
    out<<(c.enabled?1:0)<<' '<<c.temperature<<' '<<c.tint<<' '<<c.exposure<<' '<<c.contrast<<' '<<c.highlights<<' '<<c.shadows<<' '<<c.whites<<' '<<c.blacks<<' '
       <<c.texture<<' '<<c.clarity<<' '<<c.dehaze<<' '<<c.vibrance<<' '<<c.saturation<<' '
       <<c.paramHighlights<<' '<<c.paramLights<<' '<<c.paramDarks<<' '<<c.paramShadows<<' '
       <<c.splitHighlights<<' '<<c.splitMidtones<<' '<<c.splitShadows<<' '
       <<(c.blackWhite?1:0)<<' '<<c.gradingBlending<<' '<<c.gradingBalance<<' '<<c.calibrationShadowTint<<' '
       <<c.lutStrength<<' '<<c.lutInputSpace<<' '<<std::quoted(lutPathUtf8);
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
    if(lutDayUtf8&&lutNightUtf8){
        out<<' '<<c.exposureDay<<' '<<c.exposureNight<<' '<<c.dayNightMode<<' '<<c.dayNightSensitivity<<' '<<c.dayNightSmoothing
           <<' '<<c.dayCalibration<<' '<<c.nightCalibration<<' '<<std::quoted(*lutDayUtf8)<<' '<<std::quoted(*lutNightUtf8);
    }
}
// `schemaVersion` is the *file* version: v18 files stop after the LUT reference,
// v19 adds the per-section bypass mask. NOTE: PresetStore passes its own *file* version
// here (18..45), so the version number cannot gate the day/night block. The block is
// read if and only if BOTH lutDayUtf8 and lutNightUtf8 are non-null, i.e. when the
// caller knows its file contains it (it mirrors the writer, which appends the block
// when it is given both names). The names come back as UTF-8 and the caller converts
// them to wide names exactly like lutPathUtf8.
inline bool readColorSettings(std::istream& in,ColorSettings& c,std::string& lutPathUtf8,int schemaVersion=19,bool placement=false,
                              std::string* lutDayUtf8=nullptr,std::string* lutNightUtf8=nullptr){
    int blackWhite=0,enabled=0;
    if(!(in>>enabled>>c.temperature>>c.tint>>c.exposure>>c.contrast>>c.highlights>>c.shadows>>c.whites>>c.blacks
        >>c.texture>>c.clarity>>c.dehaze>>c.vibrance>>c.saturation
        >>c.paramHighlights>>c.paramLights>>c.paramDarks>>c.paramShadows
        >>c.splitHighlights>>c.splitMidtones>>c.splitShadows
        >>blackWhite>>c.gradingBlending>>c.gradingBalance>>c.calibrationShadowTint
        >>c.lutStrength>>c.lutInputSpace>>std::quoted(lutPathUtf8))||(blackWhite!=0&&blackWhite!=1)||(enabled!=0&&enabled!=1))return false;
    c.enabled=enabled!=0;
    c.blackWhite=blackWhite!=0;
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
    if(lutDayUtf8&&lutNightUtf8){
        std::string day,night;
        if(!(in>>c.exposureDay>>c.exposureNight>>c.dayNightMode>>c.dayNightSensitivity>>c.dayNightSmoothing
            >>c.dayCalibration>>c.nightCalibration>>std::quoted(day)>>std::quoted(night)))return false;
        *lutDayUtf8=std::move(day);
        *lutNightUtf8=std::move(night);
    }
    return c.validate().empty();
}
} // namespace veyra::engine
