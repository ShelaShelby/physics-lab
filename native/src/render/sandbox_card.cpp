#include "sandbox_card.h"
#include "sandbox_comp.h"
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace render {
using namespace orbit::sandbox;
namespace {
struct State {
    double count, seconds, factor, coefficient;
    struct Row { orbit::Vec3 vector; double scalar; } x[capacity],v[capacity];
};
static_assert(sizeof(State)==32*(1+2*capacity) && capacity==64 && budget==256);
}
bool SandboxCard::solve(World& w,double seconds) {
    State s{};
    s.count=double(w.bodies.size());
    s.seconds=seconds;
    s.factor=safety;
    s.coefficient=outer;
    for (std::size_t i=0;i<w.bodies.size();i++) {
        const auto& b=w.bodies[i];
        s.x[i]={b.x,b.gm};
        s.v[i]={b.v,b.radius()};
    }
    std::memcpy(state_.map,&s,sizeof s);
    if (!device_->dispatch(kernel_,{&state_},1)) return false;
    device_->barrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VkCards::kToHost);
    if (!device_->flush(true) || !device_->ok()) return false;
    std::memcpy(&s,state_.map,sizeof s);
    if (!(s.seconds>0 && s.seconds<=seconds)) return false;
    for (std::size_t i=0;i<w.bodies.size();i++)
        if (!std::isfinite(length(s.x[i].vector)+length(s.v[i].vector))) return false;
    for (std::size_t i=0;i<w.bodies.size();i++) {
        w.bodies[i].x=s.x[i].vector;
        w.bodies[i].v=s.v[i].vector;
    }
    w.contacts();
    w.record(s.seconds);
    return true;
}
bool SandboxCard::advance(VkCards* c,World& w,double seconds,const std::string& folder,const std::string& driver) {
    if (disabled_ || !c || !c->ok() || !c->float64() || w.bodies.size()<2 || seconds<=0) return false;
    if (!device_) {
        if (!guard_.started()) guard_.start(folder,"sandbox 1",driver,"",{});
        if (!guard_.allowed() || !guard_.hold()) return false;
        guard_.begin("Sandbox gravity");
        device_=c;
        std::string why;
        World ref;
        ref.reset(Dance);
        World trial=ref;
        ref.advance(units::kDay);
        bool ok=c->makeKernel(k_sandbox_comp,sizeof k_sandbox_comp,kernel_,why)
            && c->makeBuffer(sizeof(State),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true,state_,"Sandbox")
            && solve(trial,units::kDay) && trial.bodies.size()==ref.bodies.size() && trial.elapsed==ref.elapsed;
        for (std::size_t i=0;ok && i<ref.bodies.size();i++) {
            ok=length(ref.bodies[i].x-trial.bodies[i].x)<1e-12*units::kAU &&
               length(ref.bodies[i].v-trial.bodies[i].v)<1e-12*std::sqrt(units::kGMSun/units::kAU);
        }
        guard_.end("Sandbox gravity");
        guard_.finished(ok,why);
        std::printf("PLSANDBOX compute=%d %s\n",int(ok),why.c_str());
        if (!ok) { disabled_=true; return false; }
    }
    w.contacts();
    disabled_=!solve(w,seconds);
    return !disabled_;
}
void SandboxCard::shutdown() {
    if (device_) {
        device_->dropBuffer(state_);
        device_->dropKernel(kernel_);
        device_=nullptr;
    }
    if (guard_.started()) guard_.closing();
}
}
