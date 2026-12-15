#pragma once
#include "app/gpu_guard.h"
#include "orbit/sandbox.h"
#include "render/vk_card.h"
#include <string>

namespace render {
class SandboxCard {
    app::GpuGuard guard_{"gpu-sandbox-step.txt",app::GpuGuard::kLog,false,"[sandbox] ","Sandbox gravity"};
    VkCards* device_=nullptr;
    VkCards::Kernel kernel_;
    VkCards::Buf state_;
    bool disabled_=false;
    bool solve(orbit::sandbox::World& w,double seconds);
public:
    bool advance(VkCards* c,orbit::sandbox::World& w,double seconds,const std::string& folder,const std::string& driver);
    void shutdown();
};
}
