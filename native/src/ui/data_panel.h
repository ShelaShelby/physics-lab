// The Data panel (0.51): the 📈 button in the top bar (or Ctrl+D) opens it at the left of the picture. It shows the lab's data as tables (each value with its unit
// and source), plots any column against any other (with 1/x, ln x ... transforms and error bars), fits a model with uncertainties, chi^2 and residuals, sends values
// and fitted parameters to the calculator, exports CSV, reads the user's own data, and records the selected planet as the Orbit Lab runs.
// The logic is analysis/* (tested by tests/test_analysis.cpp); this file draws it.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "app/shell.h"

struct AppState;

namespace ui {

// 0.56.1 (the benchmark's ui.data_plot): the panel's whole state kept and given back; the most rows among the shown lab's tables; open the panel with that
// table plotted and a fit (its first worked analysis with a fit, else a straight line), and say which
struct DataBenchKeep;
std::shared_ptr<DataBenchKeep> dataBenchSave();
void dataBenchRestore(const std::shared_ptr<DataBenchKeep>& k);
int dataBenchLargest(const AppState& app, std::string* id, std::string* title);
std::string dataBenchShow(AppState& app);
// 0.92.0 (the benchmark's orbit.porkchop): open the panel on a celestial tool (its id, "cm:transfer") and have it drawn while the benchmark runs; dataBenchClose ends that
void dataBenchOpenTool(AppState& app, const char* id);
void dataOpenTable(AppState& app, const char* id);               // 0.105.0: open the Data panel directly on a named table
bool dataOpen();
void dataToggle();
void dataClose();
bool dataFieldActive();          // its text box had the keyboard last frame (Esc then closes the panel first)
// Every frame, open or not: the recording of the Orbit Lab keeps its samples while the panel is closed.
void dataTick(AppState& app);
// Draws it (when open) and returns where it is; {0,0,0,0} when closed.
app::shell::Rect dataPanelDraw(AppState& app, const app::shell::Frame& fr, const app::shell::Metrics& m, const std::vector<app::shell::Rect>& cards);

}  // namespace ui
