// 0.106.0: the Collider Lab's guide "What am I looking at?" (as ui/blackhole_learn.cpp): the detector's layers, why tracks curve, relativity,
// Discovery Mode (peaks, resolution, initial-state radiation), Cherenkov rings and what the model leaves out. Plain words.
// Every number in it is the lab's own, worked out by the physics modules when the guide opens (collider/pdg.h, detector.h, discovery.h,
// cherenkov.h); it adds none.
#pragma once

#include <string>
#include <vector>

namespace ui {

struct AppState;

struct CoLearnSection { std::string key, title, html; };
std::vector<CoLearnSection> colliderLearnSections();
void colliderLearnWindow(AppState& app);   // the open guide (app.coLearn == 1), if any

}  // namespace ui
