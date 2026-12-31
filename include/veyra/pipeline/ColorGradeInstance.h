#pragma once
#include "veyra/pipeline/ColorDetailPass.h"
#include "veyra/pipeline/ColorGradeTables.h"
#include "veyra/pipeline/DayNightLut.h"
#include "veyra/pipeline/GpuPassUtils.h"

namespace veyra::pipeline {
// One non-ingress grade. All video pixels stay on the GPU. Upload buffers are
// indexed by the acquired command slot, so live table edits cannot overwrite
// data still referenced by an older submission. The owner drains before close.
class ColorGradeInstance {
public:
    bool initialize(ID3D12Device* device,uint32_t commandSlots);
    bool createPass(ID3D12Device* device);
    void refresh(const engine::ColorSettings& settings);
    bool setLut(ID3D12Device* device,const float* rgb,unsigned size);
    // Day/night: loads the neutral/day/night LUTs of `settings` as one set. `sizeOut.size` gets the lattice size.
    bool loadLutSet(ID3D12Device* device,const engine::ColorLutStore& store,const engine::ColorSettings& settings,engine::ColorLutData& sizeOut);
    // 0 night .. 1 day, written by the owning graph each frame (same thread as dispatch).
    void setRuntimeDayness(float dayness){runtimeDayness_=std::clamp(dayness,0.0f,1.0f);}
    void createViews(ID3D12Device* device,DescriptorStager& stager,ID3D12Resource* input,ID3D12Resource* output);
    void stageLut(DescriptorStager& stager);
    bool dispatch(ID3D12GraphicsCommandList* list,StateTracker& tracker,uint32_t slot,
                  uint32_t width,uint32_t height,bool hdrWorking);
    bool identity()const{return tables_.identity;}
private:
    ComputePass pass_;
    ColorDetailPass detail_;   // 纹理 / 清晰度 / 去朦胧 on output_, after the grade
    ColorGradeTables tables_;
    engine::ColorSettings settings_;
    std::array<ComPtr<ID3D12Resource>,3> textures_;
    std::vector<std::array<ComPtr<ID3D12Resource>,3>> uploads_;
    ComPtr<ID3D12Resource> lut_,lutUpload_;
    ID3D12Resource* input_=nullptr;
    ID3D12Resource* output_=nullptr;
    unsigned lutSize_=0,lutPitch_=0;
    bool dirty_=true,lutPending_=false,exposureOnly_=false;
    // Day/night (see DayNightLut.h): the exposure pair is folded into the baked grade, and the LUT
    // contents are re-mixed into the existing texture through a small ring of upload buffers.
    float effectiveDayness()const;
    void applyDayness();
    bool writeMixedLut(const std::vector<float>& rgb);
    float runtimeDayness_=1.0f,bakedDayness_=-1.0f,mixedDayness_=-1.0f;
    DayNightLutSet lutSet_;
    std::vector<float> mixScratch_;
    std::array<ComPtr<ID3D12Resource>,4> lutUploadRing_{};
    unsigned lutRingIndex_=0;
    std::chrono::steady_clock::time_point mixNext_{};
    ID3D12Device* device_=nullptr;
};
}
