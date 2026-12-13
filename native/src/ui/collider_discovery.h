// 0.105.0: Collider Lab Discovery Mode panel (invariant-mass histogram & resonance energy scan).
#pragma once

#include "app/shell.h"

namespace ui {

struct AppState;

bool colliderDiscoveryOpen();
void colliderDiscoverySetOpen(bool on);
void colliderDiscoveryToggle();
void colliderDiscoveryFireBurst(AppState& app);          // Bottom bar "Burst": fires a batch into the live sample
void colliderDiscoveryBenchStart(AppState& app);         // Benchmark wait response.collider_burst: starts a 10,000-event Z0 burst
void colliderDiscoveryBenchScanIsr(AppState& app);
void colliderDiscoveryBenchScanSpread(AppState& app);   // 0.118.0: the benchmark's wait: the Z0 scan with ISR and the widest beam-energy spread   // 0.106.0: the benchmark's wait: a Z0 energy scan with initial-state radiation (Discovery Mode open)
app::shell::Rect colliderDiscoveryDraw(AppState& app, const app::shell::Frame& fr, const app::shell::Metrics& m);

}  // namespace ui
