// Shared by ui/shell.cpp (the frame, the bars, the keys, the shift) and ui/shell_orbit.cpp (what the Orbit Lab's chip, toolbar and panels hold). Not for other files.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "app/shell.h"
#include "orbit/subject_card.h"
#include "ui/orbit_panel.h"
#include "ui/shell_widgets.h"

namespace ui::shellimpl {

using app::shell::PanelId;

// One thing on the toolbar. A Split acts at once AND has its own caret that opens a panel (the Atom Lab's Nucleus and Cloud). A Button acts at once; a Menu opens its panel above it (icon and caret are one button); a Segment is a two-way switch (2D / 3D) with its own caret.
struct ToolItem {
    enum Kind { Button, Sep, Menu, Segment, Split } kind = Button;
    const char* id = "";
    std::string tip;                         // the name shown in the tooltip, with its key
    std::string word;                        // 0.22: Button: a short name drawn next to the icon (empty: the icon alone)
    sh::Icon icon = sh::Icon::Dots;
    bool on = false;
    std::function<void()> act;               // Button: what it does
    PanelId panel = PanelId::None;           // Menu / Segment: the panel its caret opens
    std::vector<std::string> labels;         // Segment: its choices
    int sel = 0;                             // Segment: the chosen one
    std::function<void(int)> pick;           // Segment: a choice was made
};

inline ToolItem separator() { ToolItem t; t.kind = ToolItem::Sep; return t; }
std::vector<ToolItem> orbitTools(AppState& app);
std::vector<ToolItem> atomTools(AppState& app, bool all = false);   // all: every optional button too (the widest toolbar: the fixed left edge is worked out from it, stage 5g)

// What the Orbit Lab's panels hold (layout is by ui/shell.cpp). closeAfter is set by a panel that wants to close once something was chosen. False / 0: not an Orbit panel.
// The Controls panel (stage 5c): one docked panel on the right with every simulation option, in sections that fold. `section` draws a section's header and says whether its body is shown;
// the lab's function draws the bodies it is told to show. The state of the panel itself (open, sections) lives in ui/shell.cpp.
using SectionFn = std::function<bool(const char* key, const char* title, bool defOpen)>;
void orbitControls(AppState& app, sh::Panel& p, const SectionFn& section);
void atomControls(AppState& app, sh::Panel& p, const SectionFn& section);
void moleculeControls(AppState& app, sh::Panel& p, const SectionFn& section);    // 0.18: the Molecule Lab's Controls panel (ui/shell_molecule.cpp)
void moleculeRotationCard(AppState& app, sh::Panel& p);                         // 0.53: the Molecule Lab's Rotation card (ui/shell_molecule.cpp)
void moleculeBondCard(AppState& app, sh::Panel& p);                             // 0.53.1: the Bond energy card (anharmonic diatomics)
app::shell::Rect moleculeBar(AppState& app, const app::shell::Frame& fr, const app::shell::Metrics& m);  // its bottom bar (style, labels, spin, Reset view); returns where it is
// 0.55.0: the Black Hole Lab (ui/shell_blackhole.cpp)
void blackholeControls(AppState& app, sh::Panel& p, const SectionFn& section);
void blackholeCard(AppState& app, sh::Panel& p);                                // the readout card
app::shell::Rect blackholeBar(AppState& app, const app::shell::Frame& fr, const app::shell::Metrics& m);   // its bottom bar (Bending, Reset view)
app::shell::Rect blackholeClocks(AppState& app, const app::shell::Frame& fr, const app::shell::Metrics& m);   // 0.72.0: the moving gas's clocks, on the picture
void blackholeRadii(AppState& app, const app::shell::Frame& fr, const app::shell::Metrics& m);   // 0.109.0: Show special radii, drawn over the picture
// 0.104.0: the Collider Lab (ui/shell_collider.cpp)
void colliderControls(AppState& app, sh::Panel& p, const SectionFn& section);
void colliderCard(AppState& app, sh::Panel& p);                                 // the event's readout card
void colliderPanes(AppState&,double,const app::shell::Metrics&);
app::shell::Rect colliderBar(AppState& app, const app::shell::Frame& fr, const app::shell::Metrics& m);    // its bottom bar (Collide, 3D / End-on, Reset view)
bool controlsOpen();
void controlsToggle();
const char* controlsSectionOf(PanelId id);       // the section an old toolbar panel's contents moved to ("" if it did not move)

double orbitPanelWidthEm(PanelId id);
bool buildOrbitPanel(PanelId id, AppState& app, sh::Panel& p, bool& closeAfter);
// The same for the Atom Lab's two toolbar panels (ui/shell_atom.cpp)
double atomPanelWidthEm(PanelId id);   // (PanelId::Chip: the Atom Lab's element dropdown; the caller asks for it only in the Atom Lab)
bool buildAtomPanel(PanelId id, AppState& app, sh::Panel& p, bool& closeAfter);

// The chip, the crumbs and the cards (strings and what they do)
struct ChipInfo {
    std::string title, sub;
    bool today = false;       // a Today button at its right end
    bool opens = false;       // a click opens its panel
    bool play = false;        // a play / pause button at its left end (stage 4: moved here from the toolbar)
    bool paused = false;      // the lab is paused (the button shows Play)
    bool stop = false;        // a Journey runs: a "Stop" button replaces Today
    int tileZ = 0;            // 0.38: the Atom Lab: the element's tile (its atomic number and symbol, in its periodic-table colour) at the left of the words
};
ChipInfo chipInfo(AppState& app);
ChipInfo blackholeChip(const AppState& app);                 // 0.55.0
std::string blackholeSubject(const AppState& app);
ChipInfo colliderChip(const AppState& app);                  // 0.104.0
std::string colliderSubject(const AppState& app);
void pickFilterClear();                                      // the Pick a body list's filter text goes (the panel was closed)
void todayAction(AppState& app);                             // the Today button: the date goes back to now (also leaves the Time panel's "Set manually" view)
std::string subjectName(const AppState& app);                // the selected thing's name (Orbit) or the element (Atom); "" if none
// The subject card (Orbit): made from the card text the picture drew (orbit/subject_card.h). False when nothing is selected.
bool subjectCardOf(const AppState& app, orbit::SubjectCard& out);
// The card's action link, if the selected thing has one (id "card.slowmoons" / "card.slowspin"; text; what it does)
struct CardAction { const char* id = ""; std::string text; std::function<void()> act; };
bool cardAction(AppState& app, CardAction& out);
// The legend: what the picture really draws (colours from orbit/marker_colors.h and the bodies' own colours)
struct LegendEntry { enum Marker { Disc, Ring, Band, Line, Cross, Dots } marker = Disc; std::vector<std::string> hex; std::string text; };
std::vector<LegendEntry> legendEntries(const AppState& app);
// Search: everything the Orbit Lab can do, as (group, label, id, action). Ids are stable ("body:Earth", "set:moons", "date:1986-02-09") so recent choices can be kept.
using SearchAdd = std::function<void(const char* group, const std::string& label, const std::string& id, std::function<void()> act)>;
void orbitSearch(AppState& app, const SearchAdd& add);
void blackholeSearch(AppState& app, const SearchAdd& add);   // 0.55.0
void colliderSearch(AppState& app, const SearchAdd& add);    // 0.104.0
void shellOpenPanel(PanelId id);                              // opens a dropdown or toolbar panel (search uses it); defined in ui/shell.cpp

// The Time panel's pieces that need state of their own
void timePanel(AppState& app, sh::Panel& p);
bool inputField(const char* id, char* buf, std::size_t n, const char* hint, float width);   // a one-line text field in the panel's look (ui/shell_orbit.cpp)

}  // namespace ui::shellimpl
