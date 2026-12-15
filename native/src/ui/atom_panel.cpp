#include "atom_panel.h"
#include "ui/shell_test.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "app/html_entities.h"
#include "changelog.h"
#include "shot.h"
#include "fonts.h"
#include "imgui.h"
#include "app_pages.h"
#include "look.h"
#include "style_draw.h"
#include "orbit/format.h"
#include "atom/atom_tools.h"
#include "atom/hfs.h"
#include "atom/zeeman.h"
#include "atom/stark.h"
#include "atom/breit_rabi.h"
#include "atom/atom_learn.h"
#include "atom/asd.h"
#include "atom/dirac.h"
#include "atom/dirac_cloud.h"
#include "atom/lifetime.h"
#include "atom/hf.h"
#include "atom/phase_wheel.h"
#include "atom/radii.h"
#include "atom/quadrupole.h"
#include "atom/radial_graph.h"
#include "atom_learn.h"
#include "shell_widgets.h"
#include "orbit_panel.h"
#include "rich_text.h"
#include "settings.h"

namespace ui {

using namespace atom;

namespace {

// ---- small helpers ----
float S() { return ImGui::GetFontSize() / 16.0f; }    // points -> window pixels (the panel's text is 16 points)
float B(float pt) { return pt * ImGui::GetStyle().FontSizeBase / 16.0f; }   // a text size for PushFont (which scales it itself)
ImU32 U32(const render::Color& c, float a = -1) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c.r, c.g, c.b, a < 0 ? c.a : a)); }
}  // namespace
// CSS hsl(h s% l% / a) (0.38: outside the unnamed namespace, so the Atom Lab chip uses the same colours)
ImU32 hsl(double h, double s, double l, double a) {
    s /= 100; l /= 100;
    const double c = (1 - std::fabs(2 * l - 1)) * s, hp = std::fmod(h, 360) / 60, x = c * (1 - std::fabs(std::fmod(hp, 2) - 1));
    double r = 0, g = 0, b = 0;
    if (hp < 1) { r = c; g = x; } else if (hp < 2) { r = x; g = c; } else if (hp < 3) { g = c; b = x; }
    else if (hp < 4) { g = x; b = c; } else if (hp < 5) { r = x; b = c; } else { r = c; b = x; }
    const double m = l - c / 2;
    return ImGui::ColorConvertFloat4ToU32(ImVec4(float(r + m), float(g + m), float(b + m), float(a)));
}
namespace {
Theme panelTheme() { return theme(look().c); }    // the panel follows the theme picked with 🎨

// 0.15 stage 5f: for the automatic checks only: the old panel prints the strings of its cards once per change (PL_LOG_CARD), as the Orbit Lab's old card does.
void logOldAtomCard(const std::string& tag, const std::vector<std::string>& lines) {
    static const bool on = std::getenv("PL_LOG_CARD") != nullptr;
    static std::map<std::string, std::string> last;
    if (!on) return;
    std::string sig;
    for (const std::string& l : lines) sig += "\t" + l;
    if (last[tag] == sig) return;
    last[tag] = sig;
    std::printf("PLATOMCARD %s%s\n", tag.c_str(), sig.c_str());
    std::fflush(stdout);
}

// 0.15 stage 5h: while a card runs (cardRun), every string it shows and the numbers of its graphs are collected and printed once per change (PL_LOG_CARD), by the old panel and by the new UI's
// data sheet alike: they call the very same functions, so a test can compare what each one showed.
std::vector<std::string>* g_capture = nullptr;
void cap(const std::string& t) { if (g_capture) g_capture->push_back(t); }
std::string num9(double v) { char b[40]; std::snprintf(b, sizeof b, "%.9g", v); return b; }
void rich(const std::string& html, bool mutedBase, float size, float gap) { cap(html); richText(html, mutedBase, size, gap); }
void cardRun(const char* tag, const std::function<void()>& body) {
    static const bool on = std::getenv("PL_LOG_CARD") != nullptr;
    std::vector<std::string> v;
    if (on) g_capture = &v;
    body();
    g_capture = nullptr;
    if (on) logOldAtomCard(std::string("card.") + tag, v);
}

void dashedRect(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col, float th, float dash) {
    auto seg = [&](ImVec2 p, ImVec2 q) {
        const float len = std::hypot(q.x - p.x, q.y - p.y);
        for (float s = 0; s < len; s += 2 * dash) {
            const float e = std::min(len, s + dash);
            dl->AddLine(ImVec2(p.x + (q.x - p.x) * s / len, p.y + (q.y - p.y) * s / len), ImVec2(p.x + (q.x - p.x) * e / len, p.y + (q.y - p.y) * e / len), col, th);
        }
    };
    seg(a, ImVec2(b.x, a.y)); seg(ImVec2(b.x, a.y), b); seg(b, ImVec2(a.x, b.y)); seg(ImVec2(a.x, b.y), a);
}

void mutedWrapped(const std::string& t, float size = 0.75f) {
    cap(t);
    ImGui::PushFont(nullptr, B(16 * size));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(displayable(t).c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

// "Auto-fit (orbit fills the canvas)" -> {"Auto-fit", "orbit fills the canvas"}; "1s · sphere" -> {"1s", "sphere"}
std::pair<std::string, std::string> splitLabel(const std::string& s) {
    const std::size_t open = s.find(" ("), dot0 = s.find(" · ");
    // 0.22: "words · note (more)" splits at the dot, so a bracket inside the note stays in the note ("pz · along z (up)" made the button "pz · along z")
    if (open != std::string::npos && !s.empty() && s.back() == ')' && (dot0 == std::string::npos || open < dot0)) return {s.substr(0, open), s.substr(open + 2, s.size() - open - 3)};
    const std::size_t dot = dot0;
    if (dot != std::string::npos) return {s.substr(0, dot), s.substr(dot + strlen(" · "))};
    return {s, ""};
}

// below explaining the chosen one.
void selectRow(AppState& app, const char* key, const char* label, const std::vector<std::pair<std::string, std::string>>& options, const std::string& cur) {
    ImGui::PushID(key);
    mutedWrapped(label, 13.0f / 16);
    const float avail = ImGui::GetContentRegionAvail().x, gap = 6 * S();
    float x = 0;
    std::string note;
    for (std::size_t i = 0; i < options.size(); i++) {
        const auto [text, sub] = splitLabel(options[i].second);
        const bool on = options[i].first == cur;
        if (on) note = sub;
        const std::string t = displayable(text);
        float w = options.size() == 2 ? (avail - gap) / 2 : ImGui::CalcTextSize(t.c_str()).x + 2 * ImGui::GetStyle().FramePadding.x + 8 * S();
        if (i > 0) { if (x + gap + w <= avail) { ImGui::SameLine(0, gap); x += gap; } else x = 0; }
        if (on) pushOn();
        if (ui::Button(t.c_str(), ImVec2(w, 0)) && !on) app.atom.setParam(key, options[i].first);
        noteItem(("old." + std::string(key) + "=" + options[i].first).c_str());     // (0.15 stage 5d: one name per button for the automatic checks; "On", "2p" ... repeat across rows)
        if (on) popOn();
        x += w;
    }
    if (!note.empty()) mutedWrapped(note, 13.0f / 16);
    ImGui::Dummy(ImVec2(0, 2 * S()));
    ImGui::PopID();
}

// the choices of the Orbital and Orientation rows (used for the first orbital and for the second one of a superposition)
using Choices = AtomChoices;
static const Choices SHELLS = {{"1s", "1s · sphere"}, {"2s", "2s · sphere with a shell"}, {"2p", "2p · dumbbell"}, {"3s", "3s · sphere with two shells"}, {"3p", "3p · dumbbell with a shell"},
                                          {"3d", "3d · four lobes, or two and a ring"}, {"4s", "4s · sphere with three shells"}, {"4p", "4p · dumbbell with two shells"}, {"4d", "4d · d shape with a shell"}, {"4f", "4f · six or eight lobes"},
                                          {"5s", "5s · sphere with four shells"}, {"5p", "5p · dumbbell with three shells"}, {"5d", "5d · d shape with two shells"}, {"5f", "5f · f shape with a shell"},   // 0.46 (B1)
                                          {"6s", "6s · sphere with five shells"}, {"6p", "6p · dumbbell with four shells"}, {"6d", "6d · d shape with three shells"}, {"6f", "6f · f shape with two shells"}};
static const Choices P_AX = {{"x", "px · along x"}, {"y", "py · along y"}, {"z", "pz · along z (up)"},
                                                          {"m+1", "m = +1 · complex state: a doughnut round z; the phase turns once round the axis"}, {"m-1", "m = −1 · complex state: the same doughnut, the phase turns the other way"}};
static const Choices D_AX = {{"z2", "dz² · two lobes and a ring"}, {"xz", "dxz · four lobes"}, {"yz", "dyz · four lobes"}, {"xy", "dxy · four lobes, flat"}, {"x2y2", "dx²−y² · four lobes on the axes"},
                                                          {"m+1", "m = +1 · complex state: the phase turns once round the z axis"}, {"m-1", "m = −1 · complex state: once round the z axis, the other way"},
                                                          {"m+2", "m = +2 · complex state: the phase turns twice round the z axis"}, {"m-2", "m = −2 · complex state: twice round the z axis, the other way"}};
static const Choices F_AX = {{"z3", "fz³ · two lobes and two rings"}, {"xz2", "fxz² · six lobes"}, {"yz2", "fyz² · six lobes"}, {"xyz", "fxyz · eight lobes"}, {"zx2y2", "fz(x²−y²) · eight lobes"},
                                                          {"xx23y2", "fx(x²−3y²) · six lobes, flat"}, {"y3x2y2", "fy(3x²−y²) · six lobes, flat"},
                                                          {"m+1", "m = +1 · complex state: the phase turns once round the z axis"}, {"m-1", "m = −1 · complex state: once round the z axis, the other way"},
                                                          {"m+2", "m = +2 · complex state: the phase turns twice round the z axis"}, {"m-2", "m = −2 · complex state: twice round the z axis, the other way"},
                                                          {"m+3", "m = +3 · complex state: the phase turns three times round the z axis"}, {"m-3", "m = −3 · complex state: three times round the z axis, the other way"}};

}  // namespace

// 0.15 stage 5d: the old panel's choices (key, value, "words · note") and its long notes in ONE place, so the new UI's Controls panel uses the very same keys, values and words
const AtomChoices& atomChoices(const std::string& key) {
    static const std::map<std::string, AtomChoices> m = {
        {"scale", {{"Auto", "Auto-fit (orbit fills the canvas)"}, {"Fixed", "Fixed (same scale for every atom)"}}},
        // (0.116.0, the owner, 13 Dec 2026: no "qstyle" row. The Accurate cloud of dots is the only quark picture: the Simple style is removed)
        {"detail", {{"Valence", "Valence quarks only"}, {"+ Gluons", "+ Gluons (grey dots)"}, {"+ Sea", "+ Sea (quark-antiquark pairs, rings)"}}},
        {"bjmode", {{"All x", "All x (integrated)"}, {"One x", "One x (Bjorken x slider)"}}},   // 0.129.0: the quark picture at one momentum fraction x (quark_tomo.h)
        {"nview", {{"3D Cloud", "3D Cloud"}, {"2D Charge Slice", "2D Charge Slice (b⊥)"}}},          // 0.129.0: Miller's transverse charge density (quark_density.h)
        {"style", {{"Density", "Density · the measured charge density, smooth with a soft edge (what electron scattering sees); nucleons only when you zoom in further"},
                   {"Nucleons", "Nucleons · " + atom::madeUpCaption("style")}}},   // (no note in brackets at the end: splitLabel would take it as the note and the rest as the button) 0.43: Fuzzy renamed, Hard balls gone
        {"dspin", {{"Unpolarised", "Unpolarised · the three spin states mixed, as in ordinary deuterium: round"},
                   {"M = ±1", "M = ±1 · the charge a little longer along the spin axis (the nucleon centres' densest region is a dumbbell)"},
                   {"M = 0", "M = 0 · the charge a little flatter (the nucleon centres' densest region is a doughnut round the spin axis)"}}},   // 0.46.5: the deuteron's spin states (CD-Bonn wave function)
        {"cheight", {{"Half-life", "Half-life (log scale, 10⁻²³ s to 10³² s)"}, {"Binding energy per nucleon", "Binding energy per nucleon (linear, 0 to 9,000 keV)"}}},
        {"blook", {{"Across", "Across the field · π and σ, both linearly polarised"}, {"Along", "Along the field · σ only, circularly polarised"}}},   // 0.54.0
        {"ostyle", {{"Modern", "Modern (real nucleus, quarks when you zoom in)"}, {"Bohr 1913", "Bohr 1913 (simple balls, as Bohr drew it)"}}},
        {"cstyle", {{"Classic", "Classic · small hard dots; each is one place the electron may be, not an electron"},
                    {"Glow", "Density glow · soft dots that add up; each is one place the electron may be, not an electron"}}},
        {"elec", {{"Hydrogen-like", "Hydrogen-like · one electron round the bare nucleus: hydrogen, or the ion with Z − 1 electrons removed. The only atom solved exactly, and the only view that shows every orbital shape"},
                  {"All", "All · the neutral atom: every electron, from relativistic Dirac-Hartree-Fock orbitals; a model, see the notes"}}},
        {"mrel", {{"Relativistic", "Relativistic · Dirac-Hartree-Fock: the electrons obey Dirac's equation, so heavy atoms have their real, smaller s and p shells and larger d and f"},
                  {"Non-relativistic", "Non-relativistic · the same calculation with the speed of light made infinite, for comparison: right for light atoms, too big s and p shells for heavy ones"}}},
        {"hrel", {{"Auto", "Auto · the Dirac cloud from cobalt (Z = 27) on, where relativity shows in the picture; below it the familiar non-relativistic orbitals (px, py, pz ...)"},   // 0.49.3
                  {"Dirac", "Dirac · the exact Dirac-equation state (n, l, j) at every Z: its large and small components, lined up (m = j) or round"},
                  {"Non-relativistic", "Non-relativistic · the Schrödinger orbitals at every Z (exact for a light ion, too big for a heavy one: U⁹¹⁺ 1s is 17 % smaller in Dirac theory)"}}},
        {"hj", {{"l + 1/2", "j = l + 1/2"}, {"l - 1/2", "j = l − 1/2"}}},
        {"rscale", {{"Shells enlarged", "Shells enlarged · the inner shells spread out so each can be seen: NOT to scale inside (a cloud's outer edge keeps its true size)"},
                    {"True scale", "True scale · every dot (or ring) at its real distance: almost all electrons are close to the nucleus"}}},
        {"vdots", {{"Easier to see", "Easier to see · the outer electron gets a quarter of the dots more than its true share, so its cloud and its jumps stand out against the core"},   // 0.54.1
                   {"True share", "True share · every electron its own share of the dots: the outer electron is 1 in Z of them (sodium 1 in 11), so its cloud and its jumps are faint"}}},
        {"sdots", {{"True share", "True share · every electron its own share of the dots, as in the atom: the outer electron is 1 in Z of them (sodium 1 in 11), so its shape is faint"},   // 0.91.0
                   {"Outer electron alone", "Outer electron alone · only the outer electron's dots, all of them: one electron's cloud alone, not the whole atom (the core is left out). Where the atom has a computed aligned cloud its shape is taken from the whole atom's multipoles (the outer electron's own were not computed), so near the core it is drawn rounder than it is"}}},
        {"show", {{"Whole atom", "Whole atom · every electron; the colours are the shells K, L, M, N ..."},
                  {"One orbital", "One orbital · one of this atom's filled orbitals, with the sign (or phase) of its wave"}}},
        {"cdens", {{"Normal", "Normal · 12,000 dots; with every electron (the whole atom), 12,000 for each electron, at most 60,000. More dots show the same probability more smoothly. They do not change the physics."},
                                                   {"High", "High · 24,000 dots; with every electron (the whole atom), 24,000 for each electron, at most 120,000. More dots show the same probability more smoothly. They do not change the physics."},
                                                   {"Ultra", "Ultra · 48,000 dots; with every electron (the whole atom), 48,000 for each electron, at most 240,000. More dots show the same probability more smoothly. They do not change the physics."}}},
        {"outline", {{"Off", "Off · No outline. (On draws a thin line round the smallest region where the electron is found 90% of the time.)"},
                                                   {"On", "On · Thin line round the smallest region where the electron is found 90% of the time. One electron, hydrogen-like model; atoms with more electrons differ."}}},
        {"phase", {{"Sign", "Sign · two colours: blue where the wave ψ is +, orange where it is −"},
                                                   {"Wheel", "Wheel · a colour for every phase of the wave, shown by the colour ring in the corner"}}},
        {"super", {{"Off", "Off · one orbital"},
                                                  {"On", "On · two orbitals at once: the cloud changes in time, at the beat frequency (quantum beats). Slowed down on screen."}}},
        {"rabi", {{"Off", "Off · no laser"},   // 0.114.0
                  {"On", "On · hydrogen 1s ↔ 2p (m = 0) driven by a laser: the cloud flips between the sphere and the dumbbell (Rabi oscillations) and decays back to 1s"}}},
        {"rabiDecay", {{"On", "On · 2p decays to 1s at hydrogen's measured rate Γ (NIST ASD): the state becomes a mixture, shown grey"},
                       {"Off", "Off · no decay: the textbook Rabi oscillations, the state stays pure"}}},
        {"cutAxis", {{"Vertical", "Vertical (contains the z axis)"}, {"Horizontal", "Horizontal (across the z axis)"}}},
        {"dirac", {{"Off", "Off · " + diracOffNote()}, {"On", "On · the Dirac levels: a level depends on j as well as n, so lines split."}}},   // 0.16 stage 1a: one table for the old row and the Controls panel
        {"orb", SHELLS}, {"orb2", SHELLS}, {"jfrom", SHELLS}, {"jto", SHELLS},
        {"pAx", P_AX}, {"dAx", D_AX}, {"fAx", F_AX}, {"pAx2", P_AX}, {"dAx2", D_AX}, {"fAx2", F_AX}};
    static const AtomChoices none;
    const auto it = m.find(key);
    return it == m.end() ? none : it->second;
}
std::pair<std::string, std::string> atomSplitLabel(const std::string& s) { return splitLabel(s); }
std::vector<std::string> atomJumpCheck(int Z, const std::string& from, const std::string& to) {
    std::vector<std::string> out;
    const Orbital& a = orbitals()[orbIndex(from)]; const Orbital& b = orbitals()[orbIndex(to)];
    const std::vector<Jump> js = jumpsBetween(Z, a.n, a.l, b.n, b.l);
    // 0.22 stage 7: the same shell twice asks for two shells; two shells of one n get the same-n note once (it ends every check; before, it was written twice and "Choose two different shells" never came)
    if (js.empty()) out.push_back(from == to ? std::string("Choose two different shells.") : std::string("Both shells have the same n (") + std::to_string(a.n) + ").");
    for (const Jump& j : js) out.push_back(jumpLine(j));
    out.push_back(std::string(kLifeNoEqualN) + " " + kAsdCredit);
    return out;
}
const char* atomNote(const std::string& which) {
    if (which == "many") return "Every electron of the neutral atom, helium to oganesson (0.41). Each orbital is a relativistic Dirac-Hartree-Fock orbital computed for this app: each electron "
        "obeys Dirac's equation in the average field of the nucleus (a small ball of charge, Gaussian in shape, not a point) and the other electrons. The configuration is NIST's ground configuration "
        "(Mt to Og: the predictions collected by Smits et al., Phys. Rep. 1035 (2023)); in an open shell a small calculation finds the ground level (its J agrees with NIST's, and with Smits et al.'s for Mt to Og), and its "
        "electrons are shared between j = l - 1/2 and l + 1/2 as in that level (thallium's one 6p electron is all 6p1/2, its level 2P1/2; lead's two are 6p1/2 with a little 6p3/2). Checked against published Dirac-Fock tables (L. Visscher and "
        "K. G. Dyall, At. Data Nucl. Data Tables 67, 207 (1997)): every orbital's average distance agrees to better than 0.002 %, for all 109 elements of the tables but one: in actinium's test configuration 7s2 5f1 (not its ground state) the calculation finds another solution, with the 5f electron far out. The dots of the whole atom are exact, independent samples "
        "of the total electron density, every filled shell averaged over directions (a full or averaged shell is round); more dots fall where more electrons are. In the Slice view the dots are "
        "made on the cut plane itself, with the density there. In the Orbit view each shell is a ring at the average distance of its electrons, with its electrons on it: a picture of the shells, "
        "not of real paths. The Radial card then shows the whole atom's distribution of distances, one peak per shell. A dot is one place where "
        "AN electron may be found, not an electron. Limits: the model treats each electron in the average field of the others: it leaves out electron correlation, the largest missing effect "
        "(with it, the summed <r²> of neon's electrons is 2.0 % larger and argon's 0.4 % smaller; M. Lesiuk and B. Jeziorski, arXiv:2311.11357 (2023), Table IX), and the Breit and QED terms "
        "(much smaller: Breit changes those <r²> by about 0.004 % (ibid.); QED makes "
        "gold's 6s 0.15 % larger: K. Sunaga, M. Salman and T. Saue, J. Chem. Phys. 157, 164101 (2022)). Model Non-relativistic shows the same calculation without relativity: compare a heavy "
        "atom such as gold, whose 6s shell is then about 21 % too big (3.70 against 3.06 bohr: Bagus, Lee and Pitzer 1975). Orbitals are a model; only the total "
        "density can be measured (X-ray and electron diffraction). The energies shown are NIST's values (marked measured, semi-empirical or theoretical), not the model's.";
    if (which == "energy") return "The energy E in the line over the picture is the one-electron, non-relativistic level, −Rydberg energy × Z²/n², with the nucleus's real mass (hydrogen: −13.60 eV). In the Orbit view it is worked out from the electron's position and speed and scaled to that level. "
                 "From cobalt (Z = 27) on, where that level is more than 1 % off, the Cloud and Slice views give the Dirac-equation energy (point nucleus) first and the non-relativistic one after it. "
                 "Fine structure, the Lamb shift and spin are not modelled otherwise, so real energies differ a little.";   // 0.46.1: the note had not followed 0.46's Dirac headline
    if (which == "phase") return "What the colours mean: a wave rises and falls, and its phase says where in that cycle it is. The colour of a dot shows the phase of the wave there. It is not a place and not how likely the electron is there (that is how many dots there are). "
                     "The orientations m = +1, −1, … are complex waves whose phase turns round the z axis (angular momentum about z of m ħ); they are mixtures of the real orientations and always use the wheel. "
                     "One electron, non-relativistic, no fine structure: all l of one n have the same energy here, and so do all m.";
    if (which == "rabi") return "A laser tuned near the Lyman-alpha line (121.6 nm) drives hydrogen between 1s and 2p (m = 0). Ω is the laser's strength (the Rabi frequency), "   // 0.114.0
                                "Δ its detuning from the line, Γ = 1/τ the rate at which 2p decays by itself (6.2647×10⁸ s⁻¹, NIST ASD). The state is a 2 × 2 density matrix ρ that follows the optical Bloch "
                                "equations (D. A. Steck, Rubidium 87 D Line Data, rev. 2.3.4, sect. 4.2, eq. 46). A π pulse (Ω t = π) moves the electron from 1s to 2p, π/2 leaves half and half "
                                "with full coherence, 2π brings it back. With decay on, the laser held on settles to the steady state ρ₂₂ = (Ω/Γ)² / (1 + 4(Δ/Γ)² + 2(Ω/Γ)²) (eq. 47), never above 1/2. "
                                "The cloud is n = ρ₁₁|ψ₁ₛ|² + ρ₂₂|ψ₂ₚ|² + 2 Re(ρ₁₂ ψ₁ₛ ψ₂ₚ*). ρ is split exactly into a pure part (weight |r|, coloured by its phase) and a fully mixed part "
                                "(weight 1 − |r|, grey: it has no phase). Limits: two levels only, one classical laser mode, the rotating-wave approximation; no fine or hyperfine structure, "
                                "no other levels, no motion of the atom. The real charge also sloshes at the light's frequency (2.5×10¹⁵ Hz): the picture is strobed once per cycle of the light. "
                                "Time is slowed so that one lifetime 1/Γ = 1.596 ns takes 2 s at Playback speed 5.";
    if (which == "super") return "Two orbitals at once, ψ = a·ψ₁ + b·ψ₂ with their own energies. The density then changes in time at the beat frequency (E₂ − E₁)/h, like two notes beating. "
                         "Real beats are far too fast to see (hydrogen 1s + 2p: about 4×10⁻¹⁶ s), so the picture is slowed down; the line under the picture gives the real period and the slow-down. "
                         "1s + 2p: the cloud's centre sloshes back and forth (an oscillating dipole). 1s + 2s: the cloud breathes. 2s + 2p: the same n has the same energy here, so there are no beats (fine structure and the Lamb shift are not modelled). "
                         "Colours are the phase of the wave relative to the first orbital: a wave's overall phase means nothing, so the colours turn only once per beat. "
                         "Playback speed sets the beat speed (4 s per beat at 5); Space pauses. One electron, non-relativistic. No photon jumps and no 90% outline while a superposition is shown. "
                         "If the two states overlap (the same state twice, or a real orientation with an m state of the same shell, such as 2px and 2p m = +1), the mixture is renormalised: the percentages are then only the amplitudes of the mix, not exact shares, and the cloud is one fixed shape.";
    if (which == "chart") return "Landscape: a block's height is either the log of the nuclide's half-life (all stable nuclides at one fixed height above the scale) or its binding energy per nucleon (a linear scale, the peak near iron and nickel); both scales are chosen for this picture and the legend gives them. A flat pale square has no height: its value is only an extrapolation. The wheel zooms about the pointer and a drag moves the picture when zoomed in. Hover and click work on the block you see on top. The names of the valley of stability (measured) and the island of stability (a prediction, not drawn) are in the legend.";
    if (which == "chain") return "On the chart: every way it can decay is a line from square to square, in the colour of the mode. The likeliest way is thick and solid, other measured ways are thinner, ways below 0.1 % are faint hairlines, "
                 "a label ending in ? marks a way whose odds are not measured, and a cross marks a nuclide whose half-life is unknown (the chain stops there). The accent-coloured disc is the walker; the chosen nuclide stays where you put it.";
    if (which == "jumpOrbit") return "How a jump is drawn: the electron glides from one circle to the other while the photon is given out or taken in (2.2 s), only to help the eye. Bohr's model has no path between circles: the electron is on one circle, and then on the other. "
          "The photon (0.49.3) is ONE photon, given out while the upper level decays: the upper level's share of the atom falls as e^(−t/τ) (Weisskopf-Wigner), and the photon's wave has a sharp front "
          "and an amplitude falling as e^(−t/2τ) behind it. The photon carries the phase away, so during the jump the atom is a mixture of the two levels, not a superposition: its charge does not swing "
          "(a classical light wave would make it swing, which Superposition shows). An absorbed photon is drawn as the time reverse, the one photon an atom takes in completely: its wave rises to a sharp tail "
          "and the upper level's share rises as e^(−(T−t)/τ). τ is slowed down to 0.2 s for every line (the real one is a few nanoseconds or much less: Lifetimes card); the jump ends after 2.2 s, "
          "when less than one dot in 48,000 is left to change. A ring at the nucleus glows in the photon's colour while the wave passes it. The wave is not to scale: its drawn wiggles grow with the real "
          "wavelength, but a real wavelength is thousands of times the atom's size, and a real photon is c τ long (half a metre for hydrogen's 2p). "
          "The photon's direction is drawn at random in the picture's plane: this view does not follow the electron's m, so the dipole pattern (the Cloud views, 0.78.0) cannot be given here. "
          "With Reduced motion on (Settings, Motion) the electron leaps at once and the photon is a short packet.";
    if (which == "jumpCloud") return "How a jump is drawn (0.49.3): the cloud is a mixture of the old and the new orbital, each with its share (below): an old dot stays with the old orbital's share and a new dot appears with the new one's, "
          "so the dots on screen are an exact sample of the mixture at every moment, slowed down. Each dot keeps the phase colour of its own orbital. "
          "The 90% outline fades out as the cloud leaves its orbital and back in after landing. "
          "The photon (0.49.3) is ONE photon, given out while the upper level decays: the upper level's share of the atom falls as e^(−t/τ) (Weisskopf-Wigner), and the photon's wave has a sharp front "
          "and an amplitude falling as e^(−t/2τ) behind it. The photon carries the phase away, so during the jump the atom is a mixture of the two levels, not a superposition: its charge does not swing "
          "(a classical light wave would make it swing, which Superposition shows). An absorbed photon is drawn as the time reverse, the one photon an atom takes in completely: its wave rises to a sharp tail "
          "and the upper level's share rises as e^(−(T−t)/τ). τ is slowed down to 0.2 s for every line (the real one is a few nanoseconds or much less: Lifetimes card); the jump ends after 2.2 s, "
          "when less than one dot in 48,000 is left to change. A ring at the nucleus glows in the photon's colour while the wave passes it. The wave is not to scale: its drawn wiggles grow with the real "
          "wavelength, but a real wavelength is thousands of times the atom's size, and a real photon is c τ long (half a metre for hydrogen's 2p). "
          "Its direction (0.78.0) is the electric-dipole pattern of the jump (Jackson, Classical Electrodynamics, 3rd ed., sect. 9.2): drawn at random in 3D with odds 1 − |n·u|², u the jump's dipole <new|r|old> made a unit vector, then seen from the camera (towards or away from you the path looks short). A jump with Δm = 0 (2p z → 1s) gives sin²θ about the z axis: no photon leaves along z, because a dipole does not radiate along its own line. A jump from an m = ±1 state (Δm = ±1) gives (1 + cos²θ)/2: most along z, half as much in the x-y plane. A real orbital such as 2p x is a mix of m = +1 and −1: its dipole points along x. An absorbed photon comes in from a direction drawn the same way. \"Emission pattern\" draws the outline. Limits: dipole (E1) light only; the light's polarisation is not drawn. "
          "With Reduced motion on (Settings, Motion) the jump is over at once and the photon is a short packet.";
    if (which == "jumpLevel") return "How a jump is drawn (an atom with two outer electrons, 0.47.3): the whole atom goes from one level to another, every electron with it: each level's cloud is its own "
          "GRASP2018 calculation (natural orbitals and their occupations), so the inner electrons change a little too. During a photon jump the atom is a mixture of the two levels, each with its share (below); "
          "putting the atom in a level by hand (no photon) is a plain cross-fade (1.2 s) that only helps the eye. Jumps only along lines NIST ASD lists between two measured levels; the wavelength and the rate A (with NIST's accuracy grade) are NIST's. "
          "A decay picks its way down with the odds of the rates; a line with no rate in NIST is offered but not picked by a decay while another way down has one. "
          "Lined up: the state M_J = J (atoms in a magnetic field or polarized light); Round: the free atom, the average over all M_J. In the Orbit view the shell rings change when the jump lands. "
          "The photon (0.49.3) is ONE photon, given out while the upper level decays: the upper level's share of the atom falls as e^(−t/τ) (Weisskopf-Wigner), and the photon's wave has a sharp front "
          "and an amplitude falling as e^(−t/2τ) behind it. The photon carries the phase away, so during the jump the atom is a mixture of the two levels, not a superposition: its charge does not swing "
          "(a classical light wave would make it swing, which Superposition shows). An absorbed photon is drawn as the time reverse, the one photon an atom takes in completely: its wave rises to a sharp tail "
          "and the upper level's share rises as e^(−(T−t)/τ). τ is slowed down to 0.2 s for every line (the real one is a few nanoseconds or much less: Lifetimes card); the jump ends after 2.2 s, "
          "when less than one dot in 48,000 is left to change. A ring at the nucleus glows in the photon's colour while the wave passes it. The wave is not to scale: its drawn wiggles grow with the real "
          "wavelength, but a real wavelength is thousands of times the atom's size, and a real photon is c τ long (half a metre for hydrogen's 2p). "
          "The photon's direction is drawn at random in the picture's plane: the lab does not follow m (or M) for these atoms, so it cannot give the dipole pattern (0.78.0: the one-electron Cloud views do). "
          "With Reduced motion on (Settings, Motion) the jump is over at once.";
    if (which == "jumpValence") return "How a jump is drawn (every electron shown, non-relativistic model, 0.46): only the outer electron changes orbital; the inner electrons stay in the same orbitals (a model: the frozen core). "
          "During a photon jump the atom is a mixture of the two levels, each with its share (below); \"Put the outer electron in\" (no photon) is a plain cross-fade (1.2 s) that only helps the eye. The photon's wavelength is a measured line (NIST ASD); "
          "where a jump has two fine-structure lines, one is chosen with odds g A (upper level's 2J+1 times its rate). The excited orbitals are frozen-core Dirac-Hartree-Fock, computed in the field of the ion's core and drawn on the neutral atom's own core (the ground atom is the neutral atom's "
          "own calculation; the two cores are almost the same): no correlation, so their energies are a few per cent from the measured levels, which is why the photon uses the measured line. "
          "Which way down the electron goes is drawn with the odds of NIST's rates. In the whole atom, with \"Outer electron's dots: Easier to see\" (the first choice), a quarter of the dots more than its true share "
          "are the outer electron's, so it can be seen; True share gives it only its own share, 1 in Z. "
          "Its dots follow its real orbital with m = 0 (p: pz, d: dz², f: fz³; s round), pointed along z so its shape shows; a free atom has no preferred direction, so its true average picture is round. "
          "\"Put the outer electron in\" (0.47) moves it to any of these orbitals with the same cross-fade and no photon, also between levels that no line joins: the lab places it so you can see its shape; "
          "a real atom changes level only by taking in or giving out energy (light or a collision). In the Orbit view the shell rings change when the jump lands. "
          "The photon (0.49.3) is ONE photon, given out while the upper level decays: the upper level's share of the atom falls as e^(−t/τ) (Weisskopf-Wigner), and the photon's wave has a sharp front "
          "and an amplitude falling as e^(−t/2τ) behind it. The photon carries the phase away, so during the jump the atom is a mixture of the two levels, not a superposition: its charge does not swing "
          "(a classical light wave would make it swing, which Superposition shows). An absorbed photon is drawn as the time reverse, the one photon an atom takes in completely: its wave rises to a sharp tail "
          "and the upper level's share rises as e^(−(T−t)/τ). τ is slowed down to 0.2 s for every line (the real one is a few nanoseconds or much less: Lifetimes card); the jump ends after 2.2 s, "
          "when less than one dot in 48,000 is left to change. A ring at the nucleus glows in the photon's colour while the wave passes it. The wave is not to scale: its drawn wiggles grow with the real "
          "wavelength, but a real wavelength is thousands of times the atom's size, and a real photon is c τ long (half a metre for hydrogen's 2p). "
          "The photon's direction is drawn at random in the picture's plane: the lab does not follow m (or M) for these atoms, so it cannot give the dipole pattern (0.78.0: the one-electron Cloud views do). "
          "With Reduced motion on (Settings, Motion) the jump is over at once.";
    if (which == "jumpValenceRel") return "How a jump is drawn (every electron shown, relativistic model, 0.47.2): each level's cloud is its own GRASP2018 calculation with every electron and their correlation "
          "(natural orbitals and their occupations), so the inner electrons change a little too. During a photon jump the atom is a mixture of the two levels, each with its share (below); \"Put the outer electron in\" "
          "(no photon) is a plain cross-fade (1.2 s) that only helps the eye. Each level has its J (3p 2P1/2 or 2P3/2 in sodium), and a jump goes only along the lines from that J; the photon's wavelength is that measured line (NIST ASD), "
          "and which way down the electron goes is drawn with the odds of NIST's rates. In the whole atom, with \"Outer electron's dots: Easier to see\" (the first choice), a quarter of the dots more than its true share "
          "are the outer electron's, so it can be seen; True share gives it only its own share, 1 in Z. "
          "Lined up: the state M_J = J (as in a magnetic field along z); Round: the free atom, the average over all M_J (a J = 1/2 level is round either way). "
          "\"Put the outer electron in\" moves it to any of these levels with the same cross-fade and no photon: the lab places it so you can see its shape; a real atom changes level only by taking in "
          "or giving out energy (light or a collision). In the Orbit view the shell rings change when the jump lands. "
          "The photon (0.49.3) is ONE photon, given out while the upper level decays: the upper level's share of the atom falls as e^(−t/τ) (Weisskopf-Wigner), and the photon's wave has a sharp front "
          "and an amplitude falling as e^(−t/2τ) behind it. The photon carries the phase away, so during the jump the atom is a mixture of the two levels, not a superposition: its charge does not swing "
          "(a classical light wave would make it swing, which Superposition shows). An absorbed photon is drawn as the time reverse, the one photon an atom takes in completely: its wave rises to a sharp tail "
          "and the upper level's share rises as e^(−(T−t)/τ). τ is slowed down to 0.2 s for every line (the real one is a few nanoseconds or much less: Lifetimes card); the jump ends after 2.2 s, "
          "when less than one dot in 48,000 is left to change. A ring at the nucleus glows in the photon's colour while the wave passes it. The wave is not to scale: its drawn wiggles grow with the real "
          "wavelength, but a real wavelength is thousands of times the atom's size, and a real photon is c τ long (half a metre for hydrogen's 2p). "
          "The photon's direction is drawn at random in the picture's plane: the lab does not follow m (or M) for these atoms, so it cannot give the dipole pattern (0.78.0: the one-electron Cloud views do). "
          "With Reduced motion on (Settings, Motion) the jump is over at once.";
    return "";
}

namespace {

std::string cellTip(int Z) { return std::to_string(Z) + " · " + name(Z) + " (" + categoryShown(Z) + ")\n" + isoLine(Z, defaultN(Z)); }

}  // namespace

ImVec2 PtGeom::cellPos(int row, int col) const {
    const float y = row <= 7 ? o.y + (row - 1) * (ch + gap) : o.y + 7 * (ch + gap) + rowGap + gap + (row - 9) * (ch + gap);
    return ImVec2(o.x + (col - 1) * (cw + gap), y);
}

// The cells and the * ** marks of the periodic table (shared by the old panel's table, the large table window and the new UI's element dropdown: same colours, same dashed edge for the
// elements with no stable isotope). Returns the element clicked, or 0.
int periodicTableCells(const PtGeom& g, int sel, ImU32 fg, ImU32 accent, ImU32 muted) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    int clicked = 0;
    ImFont* reg = fonts().regular;
    ImFont* bold = fonts().bold;
    for (int Z = 1; Z <= 118; Z++) {
        const auto [r, c] = ptPos(Z);
        const ImVec2 a = g.cellPos(r, c), b(a.x + g.cw, a.y + g.ch);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(Z);
        if (ImGui::InvisibleButton("el", ImVec2(g.cw, g.ch))) clicked = Z;
        const bool hov = ImGui::IsItemHovered();
        if (hov) ui::SetTooltip("%s", displayable(cellTip(Z)).c_str());
        ImGui::PopID();
        if (g.note) { char nm[24]; std::snprintf(nm, sizeof nm, "%s%d", g.note, Z); noteRect(nm, a.x, a.y, g.cw, g.ch); }
        const int hue = categoryHue(Z);
        const bool on = Z == sel, rad = !hasStable(Z);
        dl->AddRectFilled(a, b, hsl(hue, 70, 55, on ? 0.6 : hov ? 0.35 : 0.22), g.corner);
        if (rad) dashedRect(dl, a, b, hsl(hue, 60, 45, 0.8), 1, 2.5f * g.s);
        else dl->AddRect(a, b, hsl(hue, 60, 50, 0.5), g.corner);
        if (on) dl->AddRect(ImVec2(a.x + 1, a.y + 1), ImVec2(b.x - 1, b.y - 1), accent, 2 * g.s, 0, 2 * g.s);
        ImFont* f = on || g.boldAll ? bold : reg;
        const ImVec2 ts = f->CalcTextSizeA(g.symPx, FLT_MAX, 0, symbol(Z));
        dl->AddText(f, g.symPx, ImVec2(a.x + (g.cw - ts.x) / 2, a.y + (g.ch - ts.y) / 2), fg, symbol(Z));
    }
    const int marks[4][2] = {{6, 3}, {7, 3}, {9, 2}, {10, 2}};
    const char* mt[4] = {"*", "**", "*", "**"};
    for (int i = 0; i < 4; i++) {
        const ImVec2 a = g.cellPos(marks[i][0], marks[i][1]);
        const ImVec2 ts = reg->CalcTextSizeA(g.markPx, FLT_MAX, 0, mt[i]);
        dl->AddText(reg, g.markPx, ImVec2(a.x + (g.cw - ts.x) / 2, a.y + (g.ch - ts.y) / 2), muted, mt[i]);
    }
    return clicked;
}

namespace {

// the light-spectrum picture: every line on a log scale, then visible light to scale
void spectrumPicture(int Z, int N, const std::vector<SeenLine>& seen, bool dirac) {
    const Theme th = panelTheme();
    const float s = S(), W = ImGui::GetContentRegionAvail().x / s, H = 158;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetCursorScreenPos();
    auto P = [&](double x, double y) { return ImVec2(o.x + float(x) * s, o.y + float(y) * s); };
    ImFont* F = fonts().regular;
    const float fs = 11 * s;
    auto text = [&](const std::string& t0, double x, double y, double align, const render::Color& c) {   // y = baseline
        const std::string t = displayable(t0);
        const ImVec2 ts = F->CalcTextSizeA(fs, FLT_MAX, 0, t.c_str());
        dl->AddText(F, fs, ImVec2(o.x + float(x) * s - ts.x * float(align), o.y + float(y) * s - F->GetFontBaked(fs)->Ascent), U32(c), t.c_str());
    };
    auto width = [&](const std::string& t) { return F->CalcTextSizeA(fs, FLT_MAX, 0, t.c_str()).x / s; };
    const auto L = specLinesFor(Z, N, dirac);                              // the lines of the non-relativistic levels, or the Dirac ones when that setting is on (dirac.h): ONE list for the strip, the series names and the visible lines
    double lim1 = 0, top5 = 0;
    for (const SpecLine& l : L) { if (l.lo == 1 && l.hi == 0) lim1 = l.lam; if (l.lo == 5 && l.hi == 6) top5 = std::max(top5, l.lam); }   // (with the Dirac levels a group has several lines: its longest sets the edge)
    const double a = std::log(lim1 * 0.85), b = std::log(top5 * 1.15);
    auto X = [&](double lam) { return 8 + (std::log(lam) - a) / (b - a) * (W - 16); };
    auto lamCol = [](double lam, float al) { const Rgb c = lamColor(lam); return IM_COL32(c.r, c.g, c.b, int(al * 255)); };
    text("All lines (log scale): shorter wavelength, more energy ←", 8, 11, 0, th.muted);
    for (int x = 8; x < W - 8; x++) {
        const double lam = std::exp(a + (x - 8) / (W - 16) * (b - a));
        const bool vis = isVisibleNm(lam);
        dl->AddRectFilled(P(x, 18), P(x + 1, 48), vis ? lamCol(lam, 0.9f) : U32(th.muted, 0.12f));
    }
    for (const SpecLine& l : L) {
        const double x = X(l.lam);
        const bool vis = isVisibleNm(l.lam);
        if (l.hi == 0) {   // the series limit: dashed
            for (double y = 16; y < 50; y += 4) dl->AddLine(P(x, y), P(x, std::min(50.0, y + 2)), U32(th.fg), 1);
            continue;
        }
        dl->AddRectFilled(P(x - 0.5, 18), P(x + 0.7, 48), vis ? IM_COL32(255, 255, 255, int((l.hi - l.lo > 8 ? 0.35 : 0.9) * 255)) : U32(th.fg, l.hi - l.lo > 8 ? 0.35f : 0.9f));
    }
    double ends[2] = {-1e9, -1e9};                                         // series names: two rows, so neighbours do not collide
    for (int lo = 1; lo <= 5; lo++) {
        double fl = 0, el = 0;
        for (const SpecLine& l : L) { if (l.lo == lo && l.hi == lo + 1) fl = std::max(fl, l.lam); if (l.lo == lo && l.hi == 0) el = l.lam; }
        const std::string t = Z == 1 ? kSeries[lo] : "→ n=" + std::to_string(lo);
        const double tw = width(t), xm = std::max(tw / 2 + 4, std::min(W - tw / 2 - 4, (X(fl) + X(el)) / 2));
        const int row = xm - tw / 2 > ends[0] + 6 ? 0 : 1;
        ends[row] = xm + tw / 2;
        text(t, xm, 62 + 12 * row, 0.5, th.fg);
    }
    for (const SeenLine& sl : seen) { const double x = X(sl.lam); dl->AddTriangleFilled(P(x - 4, 12), P(x + 4, 12), P(x, 18), U32(th.accent)); }   // ▼ lines your jumps made
    auto rg = [](double v) { return v < 1 ? numText(v * 1000, 3) + " pm" : v < 1000 ? numText(v, 3) + " nm" : numText(v / 1000, 3) + " µm"; };
    text(rg(std::exp(a)), 8, 88, 0, th.muted);
    text(rg(std::exp(b)), W - 8, 88, 1, th.muted);
    const double y2 = 110;
    auto VX = [&](double lam) { return 8 + (lam - kVisibleLoNm) / (kVisibleHiNm - kVisibleLoNm) * (W - 16); };
    text("Visible light, " + fmt::fixed(kVisibleLoNm, 0) + " to " + fmt::fixed(kVisibleHiNm, 0) + " nm (to scale):", 8, y2 - 6, 0, th.muted);
    for (int x = 8; x < W - 8; x++) dl->AddRectFilled(P(x, y2), P(x + 1, y2 + 30), lamCol(kVisibleLoNm + (x - 8) / (W - 16) * (kVisibleHiNm - kVisibleLoNm), 0.28f));
    const std::vector<SpecLine> vl = visibleLinesFor(Z, N, dirac);
    for (const SpecLine& l : vl) { const double x = VX(l.lam); dl->AddRectFilled(P(x - 1.5, y2), P(x + 1.5, y2 + 30), lamCol(l.lam, 1)); }
    std::vector<SpecLine> sorted = vl;
    std::stable_sort(sorted.begin(), sorted.end(), [](const SpecLine& u, const SpecLine& v) { return v.lam < u.lam; });
    double lastX = -99;
    for (const SpecLine& l : sorted) {
        const double x = VX(l.lam);
        if (std::fabs(x - lastX) > 44) { text(fmt::fixed(l.lam, 1), std::max(20.0, std::min(double(W) - 20, x)), y2 + 44, 0.5, th.fg); lastX = x; }
    }
    if (vl.empty()) text("no lines fall in visible light", W / 2, y2 + 20, 0.5, th.muted);
    ImGui::Dummy(ImVec2(W * s, H * s));
}

// the radial probability graph (atom/radial_graph.h): P(r) against the distance from the nucleus for the orbital on screen, with three marks: the most likely distance, the average distance and how far the
// 90 % outline reaches. Drawn like the spectrum picture (same helpers, theme colours and text scaling). The curve is worked out when the orbital or Z changes, never per frame.
constexpr float kRadialH = 172;   // the picture's height in points: the same whether it shows the graph or the "changing orbital" message, so the panel below does not jump during a photon jump
void radialPicture(const RadialGraph& g, bool active) {
    const Theme th = panelTheme();
    const float s = S(), W = ImGui::GetContentRegionAvail().x / s;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetCursorScreenPos();
    auto P = [&](double x, double y) { return ImVec2(o.x + float(x) * s, o.y + float(y) * s); };
    ImFont* F = fonts().regular;
    const float fs = 11 * s;
    auto text = [&](const std::string& t0, double x, double y, double align, const render::Color& c) {   // y = baseline
        const std::string t = displayable(t0);
        const ImVec2 ts = F->CalcTextSizeA(fs, FLT_MAX, 0, t.c_str());
        dl->AddText(F, fs, ImVec2(o.x + float(x) * s - ts.x * float(align), o.y + float(y) * s - F->GetFontBaked(fs)->Ascent), U32(c), t.c_str());
    };
    const double x0 = 10, x1 = W - 10, yTop = 10, yAxis = 104;
    if (!active) {
        text("The cloud is changing orbital: the graph comes back when it lands.", W / 2, yAxis / 2, 0.5, th.muted);
        ImGui::Dummy(ImVec2(W * s, kRadialH * s));
        return;
    }
    double pMax = 0; for (double v : g.P) pMax = std::max(pMax, v);
    if (g_capture) { double sp = 0, sr = 0; for (double v : g.P) sp += v; for (double v : g.r) sr += v; cap("graph radial n=" + std::to_string(g.P.size()) + " rEnd=" + num9(g.rEnd) + " sumP=" + num9(sp) + " sumR=" + num9(sr) + " peak=" + num9(g.peak) + " mean=" + num9(g.mean) + " reach90=" + num9(g.reach90)); }
    auto X = [&](double r) { return x0 + r / g.rEnd * (x1 - x0); };
    auto Y = [&](double v) { return yAxis - v / (pMax * 1.08) * (yAxis - yTop); };
    for (std::size_t i = 0; i + 1 < g.r.size(); i++)                      // the area under the curve, a thin strip per step, then the line on top
        dl->AddQuadFilled(P(X(g.r[i]), yAxis), P(X(g.r[i]), Y(g.P[i])), P(X(g.r[i + 1]), Y(g.P[i + 1])), P(X(g.r[i + 1]), yAxis), U32(th.accent, 0.18f));
    for (std::size_t i = 0; i + 1 < g.r.size(); i++) dl->AddLine(P(X(g.r[i]), Y(g.P[i])), P(X(g.r[i + 1]), Y(g.P[i + 1])), U32(th.accent), 1.5f * s);
    dl->AddLine(P(x0, yAxis), P(x1, yAxis), U32(th.fg, 0.6f), 1);
    const double step = radialTickStep(g.rEnd);                           // ticks in Bohr radii, a round step
    for (int k = 0; k * step <= g.rEnd * (1 + 1e-9); k++) {
        const double x = X(k * step);
        dl->AddLine(P(x, yAxis), P(x, yAxis + 4), U32(th.fg, 0.6f), 1);
        text(numText(k * step, 3), x, yAxis + 15, k == 0 ? 0 : 0.5, th.muted);
    }
    text("a₀", x1, yAxis + 15, 1, th.muted);
    struct Mark { double r; const char* what; ImU32 col; bool dashed; };
    const Mark marks[3] = {{g.peak, "most likely distance", U32(th.accent), false}, {g.mean, "average distance", U32(th.fg), true}, {g.reach90, "90 % outline reaches", IM_COL32(0xe8, 0xa3, 0x5a, 255), true}};
    double ly = yAxis + 32;
    for (const Mark& m : marks) {
        if (&m == &marks[2] && g.reach90Pending) continue;                // the 90 % mark waits for the outline (0.13 stage 3): no mark and no legend row until it is known
        if (m.r <= g.rEnd) {                                              // the mark on the graph (the 90 % reach can lie outside a very small picture only if the edge cuts it: then it is in the legend alone)
            const double x = X(m.r);
            if (m.dashed) { for (double y = yTop; y < yAxis; y += 5) dl->AddLine(P(x, y), P(x, std::min(yAxis, y + 3)), m.col, 1.5f * s); }
            else dl->AddLine(P(x, yTop), P(x, yAxis), m.col, 1.5f * s);
        }
        dl->AddLine(P(x0, ly - 4), P(x0 + 18, ly - 4), m.col, 1.5f * s);   // the legend row: the line's look and the value in a₀ and Å
        text(radialMarkText(m.what, m.r), x0 + 24, ly, 0, th.fg);
        ly += 15;
    }
    ImGui::Dummy(ImVec2(W * s, kRadialH * s));
}

// the card: the graph for the orbital on screen, or why there is none
// 0.39.1: the whole atom's radial distribution (Electrons All): D(r) = sum of occ r^2 R^2 (hf.h, totalRadial; it integrates to the number of electrons), drawn as r D(r) against
// log r: then the area under each shell's peak is in proportion to its electrons, and the shells of a heavy atom (from 0.01 to 10 Bohr radii) all show. Each shell (K, L, M ...) is a thin
// curve in its colour of the cloud views, the whole atom the thick line; with Show One orbital its curve is filled. Worked out when the atom or the orbital changes.
void manyRadialPicture(const hf::Atom& a, int one) {
    struct Curve { int n; std::vector<double> v; };
    static const hf::Atom* cA = nullptr;
    static int cOne = -2;
    static std::vector<double> lr, tot, sel;
    static std::vector<Curve> shells;
    constexpr int K = 360;
    if (cA != &a || cOne != one) {
        double r0 = 1e9, rOut = 0;
        for (const hf::Subshell& sh : a.sub) if (sh.occ) { r0 = std::min(r0, hf::meanRadius(sh)); rOut = std::max(rOut, hf::meanRadius(sh)); }
        const double lo = std::log10(0.08 * r0), hi = std::log10(4 * rOut);
        lr.assign(K + 1, 0); tot.assign(K + 1, 0); sel.assign(K + 1, 0); shells.clear();
        for (const hf::Subshell& sh : a.sub) if (sh.occ) { bool have = false; for (const Curve& c : shells) have |= c.n == sh.n; if (!have) shells.push_back({sh.n, std::vector<double>(K + 1, 0)}); }
        std::sort(shells.begin(), shells.end(), [](const Curve& x, const Curve& y) { return x.n < y.n; });
        for (int i = 0; i <= K; i++) {
            lr[i] = lo + (hi - lo) * i / K;
            const double r = std::pow(10.0, lr[i]);
            for (std::size_t j = 0; j < a.sub.size(); j++) {
                const hf::Subshell& sh = a.sub[j];
                if (!sh.occ) continue;
                const double v = r * sh.occ * hf::radialDensity(sh, r);   // r D(r): electrons per unit of ln r
                tot[i] += v;
                for (Curve& c : shells) if (c.n == sh.n) c.v[std::size_t(i)] += v;
                if (int(j) == one) sel[i] = v;
            }
        }
        cA = &a; cOne = one;
    }
    const Theme th = panelTheme();
    const float s = S(), W = ImGui::GetContentRegionAvail().x / s;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetCursorScreenPos();
    auto P = [&](double x, double y) { return ImVec2(o.x + float(x) * s, o.y + float(y) * s); };
    ImFont* F = fonts().regular;
    const float fs = 11 * s;
    auto text = [&](const std::string& t0, double x, double y, double align, const render::Color& c) {
        const std::string t = displayable(t0);
        const ImVec2 ts = F->CalcTextSizeA(fs, FLT_MAX, 0, t.c_str());
        dl->AddText(F, fs, ImVec2(o.x + float(x) * s - ts.x * float(align), o.y + float(y) * s - F->GetFontBaked(fs)->Ascent), U32(c), t.c_str());
    };
    const double x0 = 10, x1 = W - 10, yTop = 10, yAxis = 104;
    double vMax = 0; for (double v : tot) vMax = std::max(vMax, v);
    if (g_capture) { double st = 0; for (double v : tot) st += v; cap("graph radial many Z=" + std::to_string(a.Z) + " shells=" + std::to_string(shells.size()) + " sum=" + num9(st)); }
    auto X = [&](double l) { return x0 + (l - lr.front()) / (lr.back() - lr.front()) * (x1 - x0); };
    auto Y = [&](double v) { return yAxis - v / (vMax * 1.08) * (yAxis - yTop); };
    if (one >= 0) for (int i = 0; i < K; i++) dl->AddQuadFilled(P(X(lr[i]), yAxis), P(X(lr[i]), Y(sel[i])), P(X(lr[i + 1]), Y(sel[i + 1])), P(X(lr[i + 1]), yAxis), U32(th.accent, 0.3f));
    for (const Curve& c : shells) {
        const PhaseRgb q = phaseRgb(AtomLab::shellPhase(c.n), th.light);
        const render::Color col{q.r, q.g, q.b, 1};
        int ip = 0;
        for (int i = 0; i < K; i++) { dl->AddLine(P(X(lr[i]), Y(c.v[i])), P(X(lr[i + 1]), Y(c.v[i + 1])), U32(col, 0.9f), 1.2f * s); if (c.v[i] > c.v[ip]) ip = i; }
        text(hf::shellLetter(c.n), X(lr[ip]), Y(c.v[ip]) - 3, 0.5, col);
    }
    for (int i = 0; i < K; i++) dl->AddLine(P(X(lr[i]), Y(tot[i])), P(X(lr[i + 1]), Y(tot[i + 1])), U32(th.fg, 0.85f), 1.6f * s);
    dl->AddLine(P(x0, yAxis), P(x1, yAxis), U32(th.fg, 0.6f), 1);
    for (int e = -4; e <= 2; e++) {                                         // decades of the Bohr radius
        if (e < lr.front() - 1e-9 || e > lr.back() + 1e-9) continue;
        const double x = X(e);
        dl->AddLine(P(x, yAxis), P(x, yAxis + 4), U32(th.fg, 0.6f), 1);
        text(numText(std::pow(10.0, e), 3), x, yAxis + 15, 0.5, th.muted);
    }
    text("a₀, log scale", x1, yAxis + 30, 1, th.muted);
    text(one >= 0 ? "thick line: the whole atom · filled: the chosen orbital" : "thick line: the whole atom · thin lines: its shells", x0, yAxis + 30, 0, th.fg);
    ImGui::Dummy(ImVec2(W * s, kRadialH * s * 0.82f));
}

void radialCard(const AtomLab& L) {
    if (L.manyOn()) {                                              // 0.39.1: every electron: the whole atom's distribution (0.39 drew a stale one-electron graph)
        manyRadialPicture(*L.manyAtom(), L.manySub());
        mutedWrapped("The radial distribution of the whole neutral atom (" + L.manyModel() + " orbitals): how many electrons are found at each distance from the nucleus, all directions together. "
                     "Drawn as r × D(r) against a log scale of distance, so the area under each shell's peak is in proportion to its number of electrons. The peaks are the shells K, L, M …: "
                     "the reason chemists speak of shells, seen in the real density.", 12.0f / 16);
        return;
    }
    const RadialMode mode = L.radialMode();
    if (mode == RadialMode::Superposition) {
        mutedWrapped("No radial graph while a superposition is shown: it is drawn for one orbital, and the mixed cloud has its own distribution of distances (for some pairs it changes with the beat, and an overlapping pair is renormalised). "
                     "Switch Superposition off to see it.", 12.0f / 16);
        return;
    }
    if (L.diracCloudOn()) {                                       // 0.49.3: the Dirac cloud's own curve, P^2 + Q^2 (dirac_cloud.h); no 90 % mark (the outline is the non-relativistic shape's)
        const Orbital& o = orbitals()[std::size_t(L.fullOrb())];
        const DiracGraph d = diracGraph(L.p.Z, o.n, diracKappa(o.l, L.diracJ2()));
        RadialGraph gs; gs.n = o.n; gs.l = o.l; gs.Z = L.p.Z; gs.r = d.r; gs.P = d.D; gs.rEnd = d.rEnd; gs.peak = d.peak; gs.mean = d.mean; gs.maxima = d.maxima; gs.reach90Pending = true;
        gs = radialGraphInA0(gs, L.lenScale());
        radialPicture(gs, mode == RadialMode::Shown);
        mutedWrapped("The Dirac state " + L.diracText() + ": P² + Q², its large and small components together (radial probability density, area 1). No 90 % mark: the outline is drawn for the non-relativistic orbitals only.", 12.0f / 16);
        mutedWrapped(kRadialAxisNote, 12.0f / 16);
        return;
    }
    static int id = -1, Z = -1;
    static RadialGraph g;
    if (mode == RadialMode::Shown && (L.stateId() != id || L.p.Z != Z)) { g = radialGraphNoWait(L.stateId(), L.p.Z, L.gpuOutline); id = L.stateId(); Z = L.p.Z; }   // only when the orbital or Z changes (0.13 stage 3: the 90 % mark may come a frame later, when the GPU has made the outline: no wait)
    if (mode == RadialMode::Shown && g.reach90Pending) completeReach90(g, id, Z, L.gpuOutline);
    const RadialGraph gs = radialGraphInA0(g, L.lenScale());      // 0.46.4: the graph is worked out in the model's unit, a_mu (the reduced-mass Bohr radius); drawn and labelled in a0 (0.107.3: P divided by a_mu / a0 too, area 1)
    if (L.starkCloudOn()) {                                       // 0.107.3 (M2): the parabolic state mixes l; this curve is the field-free orbital's
        int n1 = 0, n2 = 0, m = 0;
        L.starkPar(n1, n2, m);
        mutedWrapped("This graph is the field-free " + L.lvl(L.fullOrb()) + " orbital's radial distribution, not the cloud's. The cloud shows the parabolic state (n1, n2, m) = (" + std::to_string(n1) + ", " + std::to_string(n2) + ", " +
                     std::to_string(m) + "), a mix of every l of n = " + std::to_string(n1 + n2 + std::abs(m) + 1) + " with its own distribution of distances.", 12.0f / 16);
    }
    radialPicture(gs, mode == RadialMode::Shown);
    mutedWrapped(kRadialAxisNote, 12.0f / 16);
    mutedWrapped(kRadialNote, 12.0f / 16);
}

// the real spectrum (atom/asd.h): the lab's lines and NIST's measured lines for ONE comparison, on one log wavelength axis, drawn like the spectrum picture (same helpers, theme colours, text scaling).
// Top row: the lab's lines (accent). Bottom row: NIST's lines (text colour): a measured (observed) line is solid, a Ritz-only one is fainter; a line with an ASD intensity is as tall as the logarithm of that
// intensity within this spectrum (a rough relative value), one without any intensity is short and equal, so no brightness is implied.
struct RealTick { double nm; float h; bool observed; };
constexpr float kRealH = 112;
void realStrip(const std::vector<double>& lab, const std::vector<RealTick>& real, const char* realName, const char* labTitle) {
    const Theme th = panelTheme();
    const float s = S(), W = ImGui::GetContentRegionAvail().x / s;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetCursorScreenPos();
    auto P = [&](double x, double y) { return ImVec2(o.x + float(x) * s, o.y + float(y) * s); };
    ImFont* F = fonts().regular;
    const float fs = 11 * s;
    auto text = [&](const std::string& t0, double x, double y, double align, const render::Color& c) {   // y = baseline
        const std::string t = displayable(t0);
        const ImVec2 ts = F->CalcTextSizeA(fs, FLT_MAX, 0, t.c_str());
        dl->AddText(F, fs, ImVec2(o.x + float(x) * s - ts.x * float(align), o.y + float(y) * s - F->GetFontBaked(fs)->Ascent), U32(c), t.c_str());
    };
    if (g_capture) { double sl = 0, sn = 0, sh = 0; int ob = 0; for (double v : lab) sl += v; for (const RealTick& t : real) { sn += t.nm; sh += t.h; ob += t.observed; } cap(std::string("graph strip ") + realName + " lab=" + std::to_string(lab.size()) + " sumLab=" + num9(sl) + " real=" + std::to_string(real.size()) + " sumNm=" + num9(sn) + " sumH=" + num9(sh) + " observed=" + std::to_string(ob)); }
    double lo = 1e300, hi = 0;
    for (double v : lab) { lo = std::min(lo, v); hi = std::max(hi, v); }
    for (const RealTick& t : real) { lo = std::min(lo, t.nm); hi = std::max(hi, t.nm); }
    const double a = std::log(lo * 0.85), b = std::log(hi * 1.15);
    auto X = [&](double nm) { return 8 + (std::log(nm) - a) / (b - a) * (W - 16); };
    text(labTitle, 8, 11, 0, th.muted);
    for (double v : lab) dl->AddLine(P(X(v), 16), P(X(v), 40), U32(th.accent), 1.5f * s);
    text(std::string("NIST: ") + realName, 8, 58, 0, th.muted);
    for (const RealTick& t : real) {
        const double h = 24 * t.h;
        dl->AddLine(P(X(t.nm), 87), P(X(t.nm), 87 - h), U32(th.fg, t.observed ? 0.9f : 0.5f), 1.0f * s);
    }
    auto rg = [](double v) { return v < 1 ? numText(v * 1000, 3) + " pm" : v < 1000 ? numText(v, 3) + " nm" : numText(v / 1000, 3) + " µm"; };
    text(rg(std::exp(a)), 8, 104, 0, th.muted);
    text(rg(std::exp(b)), W - 8, 104, 1, th.muted);
    ImGui::Dummy(ImVec2(W * s, kRealH * s));
}

std::vector<RealTick> realTicks(const AsdSpectrum& sp) {
    std::vector<RealTick> out;
    double lo = 1e300, hi = 0;
    for (int i = 0; i < sp.count; i++) { const double v = asdIntensity(sp.lines[i]); if (!std::isnan(v) && v > 0) { lo = std::min(lo, v); hi = std::max(hi, v); } }
    for (int i = 0; i < sp.count; i++) {
        const AsdLine& l = sp.lines[i];
        const double v = asdIntensity(l);
        const float h = std::isnan(v) || v <= 0 ? 0.35f : hi > lo ? float(0.45 + 0.55 * (std::log(v) - std::log(lo)) / (std::log(hi) - std::log(lo))) : 0.8f;   // 0.35: no intensity given
        out.push_back({l.nm, h, l.observed != 0});
    }
    return out;
}

// the card: (a) the ion the lab models, then (b) the neutral atom, kept apart; what is missing is said
void realSpectrumCard(int Z, int N, bool dirac) {
    static int cz = -1, cn = -1; static bool cd = false;
    static std::vector<double> lab;
    static std::vector<RealTick> ion, atomT;
    static std::vector<IonCompare> cmp;
    static std::vector<FineCompare> cmpD;
    if (Z != cz || N != cn || dirac != cd) {                                          // the data is static: looked up when the element or isotope changes, not every frame
        lab.clear();
        for (const SpecLine& l : specLinesFor(Z, N, dirac)) if (l.hi > 0 && l.hi <= 6) lab.push_back(l.lam);   // the lines the strip above draws: with the Dirac levels on, the Dirac lines
        ion = realTicks(asdIon(Z)); atomT = realTicks(asdAtom(Z)); cmp = compareIon(Z, N); cmpD = dirac ? compareIonDirac(Z, N) : std::vector<FineCompare>();
        cz = Z; cn = N; cd = dirac;
    }
    auto plain = [](const std::string& t) { cap(t); ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(displayable(t).c_str()); ImGui::PopTextWrapPos(); };
    plain(asdIonTitle(Z));
    if (asdIon(Z).status == AsdStatus::Lines) {
        const char* const labTitle = dirac ? "The lab's lines (one electron, Dirac levels)" : "The lab's lines (one electron)";
        realStrip(lab, ion, asdIon(Z).name, labTitle);
        if (dirac) for (const FineCompare& c : cmpD) { if (c.hi == c.lo + 1) mutedWrapped(asdFineRow(c), 12.0f / 16); }   // the first line of each series, split: the lab's Dirac lines against NIST's components, with the miss with and without Dirac
        else for (const IonCompare& c : cmp) {                              // the first line of each series: the lab's number against NIST's components
            if (c.hi != c.lo + 1) continue;
            std::string verdict = c.offsetNm == 0 ? "the lab's line is inside NIST's components" : std::string("the lab's line is ") + numText(std::fabs(c.offsetNm) / c.labNm * 100, 2) + " % " + (c.offsetNm > 0 ? "longer" : "shorter") + " than all of them";
            mutedWrapped("n = " + std::to_string(c.hi) + " → " + std::to_string(c.lo) + ": lab " + numText(c.labNm, 7) + " nm; NIST " + numText(c.minNm, 7) + (c.components > 1 ? " to " + numText(c.maxNm, 7) : "") + " nm; " + verdict, 12.0f / 16);
        }
    } else mutedWrapped(asdMissingText(asdIon(Z)), 12.0f / 16);
    mutedWrapped(dirac ? asdIonNoteDirac(Z) : asdIonNote(Z), 12.0f / 16);
    ImGui::Dummy(ImVec2(0, 4 * S()));
    plain(asdAtomTitle(Z));
    if (asdAtom(Z).status == AsdStatus::Lines) realStrip(lab, atomT, asdAtom(Z).name, dirac ? "The lab's lines (one electron, Dirac levels)" : "The lab's lines (one electron)");
    else mutedWrapped(asdMissingText(asdAtom(Z)), 12.0f / 16);
    mutedWrapped(asdAtomNote(Z), 12.0f / 16);
    mutedWrapped(kAsdMeasuredNote, 12.0f / 16);
    mutedWrapped(std::string("Selection. (a): ") + kAsdSelectIon + ". (b): " + kAsdSelectAtom + ".", 12.0f / 16);
    mutedWrapped(kAsdCredit, 12.0f / 16);
}

// the nuclear size and shape card (atom/radii.h, atom/quadrupole.h): the measured charge radius of the nucleus on screen next to the usual rule's, what a charge radius is, then where its SHAPE comes from (a measured quadrupole moment,
// B(E2) or an estimate), its sign and what spin 0 and 1/2 mean, and the limits. Table look-ups and text: nothing here runs per frame except the card's own drawing.
void nuclearSizeCard(AppState& app) {
    const AtomParams& p = app.atom.p;
    mutedWrapped(std::string("The nucleus on screen: ") + name(p.Z) + "-" + std::to_string(p.Z + p.N) + ".", 12.0f / 16);
    for (const std::string& l : nuclearSizeLines(p.Z, p.N)) mutedWrapped(l, 12.0f / 16);
    mutedWrapped(chargeRadiusExplain(), 12.0f / 16);
    mutedWrapped(kRadiiCredit, 12.0f / 16);
    for (const std::string& l : nuclearShapeLines(p.Z, p.N)) mutedWrapped(l, 12.0f / 16);
    mutedWrapped(shapeExplain(), 12.0f / 16);
    mutedWrapped(kQuadCredit, 12.0f / 16);
}

// the lifetimes card (atom/lifetime.h): how long the state on screen lives and how likely each jump is, from NIST ASD's transition probabilities, and a check of any jump between two shells (allowed, with its rate; or why not)
void lifetimeCard(AppState& app) {
    const AtomParams& p = app.atom.p;
    mutedWrapped(lifeExplain(), 12.0f / 16);
    std::vector<Level> levels;                                         // the state on screen: every j of its shell (the lab's orbitals have no j); the Orbit view has only n, so every l and j of it
    std::string what;
    if (p.view == "Orbit") { for (int l = 0; l < p.n; l++) for (int j2 = std::max(1, 2 * l - 1); j2 <= 2 * l + 1; j2 += 2) levels.push_back({p.n, l, j2}); what = "n = " + std::to_string(p.n) + " (the Orbit view has no l: every l and j of this n)"; }
    else { const Orbital& o = orbitals()[orbIndex(p.orb)]; for (int j2 = std::max(1, 2 * o.l - 1); j2 <= 2 * o.l + 1; j2 += 2) levels.push_back({o.n, o.l, j2}); what = shellName(o.n, o.l) + " (the lab's orbital has no j: both j of this shell)"; }
    mutedWrapped("The state on screen: " + what + ", for " + ionLabel(p.Z) + ".", 12.0f / 16);
    bool meta = false;
    for (const Level& lv : levels) { const Life life = lifeOf(p.Z, lv); mutedWrapped(lifeLine(p.Z, life), 12.0f / 16); meta = meta || life.metastable; }
    if (meta) mutedWrapped(metastableText(p.Z), 12.0f / 16);
    selectRow(app, "jfrom", "Check a jump: from (the upper shell)", SHELLS, p.jfrom);
    selectRow(app, "jto", "to (the lower shell)", SHELLS, p.jto);
    const std::vector<std::string> jl = atomJumpCheck(p.Z, p.jfrom, p.jto);
    for (const std::string& line : jl) mutedWrapped(line, 12.0f / 16);
    if (shellLogOn()) { std::string all = "jumpcheck"; for (const std::string& line : jl) all += " | " + line; auditNote(all); }   // (0.15 stage 5e: for the automatic checks)
}

// the little particle box of the Temperature card: solid = locked and jiggling, liquid = flowing, gas = flying
struct TempBox {
    struct P { double sx, sy, x, y, vx, vy, a, b, w1, w2; };
    std::vector<P> P_;
    std::optional<std::string> prev;
    bool init = false;
    double t = 0;
    std::mt19937 rng{12345};
    double rand() { return std::uniform_real_distribution<double>(0, 1)(rng); }
    // returns the state shown
    std::optional<std::string> draw(int Z, double T, double dt) {
        const double W = 280, H = 120, R = 5.2;
        const int N = 32;
        if (!init) {
            const int cols = 8;
            const double gap = 15, x0 = (W - (cols - 1) * gap) / 2, y0 = H - 12 - 3 * gap;
            for (int i = 0; i < N; i++) { const double sx = x0 + (i % cols) * gap, sy = y0 + (i / cols) * gap; P_.push_back({sx, sy, sx, sy, 0, 0, rand() * 6.28, rand() * 6.28, 9 + rand() * 6, 9 + rand() * 6}); }
            init = true;
        }
        t += dt;
        const Temp& td = tempData(Z);
        const auto st = tempState(Z, T);
        const int hue = categoryHue(Z);
        const double m = td.melt, b = td.boil;
        const double hi = std::isnan(b) ? kTMax : b, m0 = std::isnan(m) ? 0 : m;
        const double frac = std::max(0.0, std::min(1.0, (T - m0) / std::max(1.0, hi - m0)));
        const double heat = std::sqrt(T / kTMax);
        if (st && *st == "liquid" && prev && *prev == "solid") for (P& q : P_) { q.vx = (rand() - .5) * 30; q.vy = (rand() - .5) * 30; }
        if (st && *st == "gas" && !(prev && *prev == "gas")) for (P& q : P_) { const double an = rand() * 6.28; q.vx = std::cos(an) * 60; q.vy = std::sin(an) * 60; }
        prev = st;
        for (P& q : P_) {
            if (!st || *st == "solid") {
                const double A = !st ? 0 : 0.35 + 2.9 * std::sqrt(T / std::max(1.0, td.flag == 's' ? b : m)), k = 1 - std::exp(-7 * dt);
                const double tx = q.sx + A * std::sin(t * q.w1 + q.a), ty = q.sy + A * std::sin(t * q.w2 + q.b);
                q.x += (tx - q.x) * k; q.y += (ty - q.y) * k; q.vx = q.vy = 0;
            } else {
                const bool liquid = *st == "liquid";
                const double kick = liquid ? 35 + 110 * frac : 0;
                if (liquid) {
                    q.vy += 300 * dt;
                    q.vx += (W / 2 - q.x) * 1.6 * dt + (rand() - .5) * kick * std::sqrt(dt) * 3;
                    q.vy += (rand() - .5) * kick * std::sqrt(dt) * 3;
                    const double d = std::exp(-2.2 * dt);
                    q.vx *= d; q.vy *= d;
                } else {
                    const double sp = std::hypot(q.vx, q.vy) > 0 ? std::hypot(q.vx, q.vy) : 1, tg = 55 + 110 * heat;
                    q.vx *= 1 + (tg / sp - 1) * std::min(1.0, 3 * dt); q.vy *= 1 + (tg / sp - 1) * std::min(1.0, 3 * dt);
                }
                q.x += q.vx * dt; q.y += q.vy * dt;
                if (q.x < R) { q.x = R; q.vx = std::fabs(q.vx); }
                if (q.x > W - R) { q.x = W - R; q.vx = -std::fabs(q.vx); }
                if (q.y < R) { q.y = R; q.vy = std::fabs(q.vy); }
                if (q.y > H - R) { q.y = H - R; q.vy = -std::fabs(q.vy) * (liquid ? 0.3 : 1); }
            }
        }
        if (st && *st == "liquid")                                         // atoms in a liquid touch but cannot overlap
            for (int it = 0; it < 3; it++)
                for (int i = 0; i < N; i++)
                    for (int j = i + 1; j < N; j++) {
                        P &a = P_[i], &c = P_[j];
                        const double dx = c.x - a.x, dy = c.y - a.y, d = std::hypot(dx, dy), md = 2 * R - 0.6;
                        if (d < md && d > 0.01) { const double push = (md - d) / 2 / d; a.x -= dx * push; a.y -= dy * push; c.x += dx * push; c.y += dy * push; }
                    }
        // draw, scaled to the panel's width
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float width = ImGui::GetContentRegionAvail().x, k = width / float(W);
        const ImVec2 o = ImGui::GetCursorScreenPos();
        dl->AddRectFilled(o, ImVec2(o.x + width, o.y + float(H) * k), col(look().c.neutral, 26/255.f), 6 * S());
        dl->AddRect(ImVec2(o.x + 0.5f * k, o.y + 0.5f * k), ImVec2(o.x + width - 0.5f * k, o.y + float(H - 0.5) * k), col(look().c.neutral, 128/255.f), 6 * S());
        for (const P& q : P_) {
            const ImVec2 c(o.x + float(q.x) * k, o.y + float(q.y) * k);
            dl->AddCircleFilled(c, float(R) * k, hsl(hue, 70, st && *st == "gas" ? 62 : 55, 1));
            dl->AddCircle(c, float(R) * k, hsl(hue, 60, 30, 0.7), 0, 1);
        }
        ImGui::Dummy(ImVec2(width, float(H) * k));
        return st;
    }
};
TempBox g_tempBox;

// the Temperature card: shared by the old panel and the new UI's data sheet
void temperatureCard(AppState& app) {
        auto v2T = [](double v) { return kTMax * (v / 1000) * (v / 1000); };
        auto T2v = [](double T) { return 1000 * std::sqrt(T / kTMax); };
        ImGui::TextUnformatted("Temperature");
        int tv = int(std::lround(T2v(app.tempK)));
        ImGui::SetNextItemWidth(-1);
        if (ui::SliderInt("##temp", &tv, 0, 1000, "")) app.tempK = v2T(tv);
        const int Zs = app.atom.p.Z;
        rich(tempStateHtml(Zs, app.tempK), true, 13.0f / 16, 0.2f);
        rich(tempSpeedHtml(Zs, app.tempK), true, 12.0f / 16, 0.2f);
        g_tempBox.draw(Zs, app.tempK, std::min(0.05, double(ImGui::GetIO().DeltaTime)));
        auto jump = [&](const char* txt, double T) { if (ui::Button(displayable(txt).c_str())) { if (!std::isnan(T)) app.tempK = std::max(0.0, std::min(kTMax, T)); } };
        const Temp& td = tempData(Zs);
        jump("❄ Cold", 3); ImGui::SameLine();
        jump("🏠 Room", kTRoom); ImGui::SameLine();
        jump("🔥 Just melted", td.flag == 's' ? td.boil - 1 : std::isnan(td.melt) ? td.boil - 0.5 : td.melt + 1);
        jump("💨 Just boiled", std::isnan(td.boil) ? NAN : td.boil + 1);
        ImGui::SetNextItemOpen(app.tempDetails);
        app.tempDetails = ImGui::TreeNodeEx(displayable("🌡 What is temperature, really?").c_str(), ImGuiTreeNodeFlags_NoTreePushOnOpen);
        if (app.tempDetails) {
            ImGui::PushTextWrapPos(0);
            rich(kTempDetailsHtml, true, 13.0f / 16, 0.4f);
            ImGui::PopTextWrapPos();
        }
        mutedWrapped(kTempNote, 12.0f / 16);
}


}  // namespace

// ---------------------------------------------------------------- the lab picker
void openLab(AppState& app, int lab) {
    if (app.lab == lab) return;
    app.lab = lab;
    if (!app.visited[lab] && look().reduced) app.paused = true;   // reduced motion: a lab starts still
    app.visited[lab] = true;
}

// 0.54.0: the line the field splits (atom/zeeman.h), on the Spectrum tab while the field is on: (1) the components on a shift axis, each a bar as tall as its strength seen from
// where the Look setting puts the viewer, with a mark on top that tells pi from sigma+ and sigma- (a square, an up or a down triangle; not colour alone) and a legend; hover: the
// shift in cm^-1, nm and Lorentz units; (2) the line's two levels with their M sublevels and the allowed arrows (the splitting enlarged, the gap between the levels not to scale).
static void zeemanMark(ImDrawList* dl, ImVec2 c, float r, int q, ImU32 col) {
    if (q == 0) dl->AddRectFilled(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), col);
    else if (q > 0) dl->AddTriangleFilled(ImVec2(c.x - r * 1.2f, c.y + r), ImVec2(c.x + r * 1.2f, c.y + r), ImVec2(c.x, c.y - r * 1.2f), col);
    else dl->AddTriangleFilled(ImVec2(c.x - r * 1.2f, c.y - r), ImVec2(c.x + r * 1.2f, c.y - r), ImVec2(c.x, c.y + r * 1.2f), col);
}
static void zeemanCard(AppState& app) {
    namespace z = atom::zeeman;
    const AtomLab& L = app.atom;
    const AtomParams& p = L.p;
    const int kind = L.zeemanKind(), k = L.zeemanLine();
    if (kind < 0 || k < 0) { mutedWrapped("The magnetic field is on, but this atom has no line of the lab's levels to split.", 12.0f / 16); return; }
    const z::Line& ln = z::labLines(p.Z, p.N, kind)[std::size_t(k)].line;
    const bool along = p.blook == "Along";
    const double B = p.bfield, lor = B * z::lorentzCmPerT();
    const std::vector<z::Component> comps = z::components(ln, B, z::gsCodata());
    char b[200];
    std::snprintf(b, sizeof b, "%s in %.4g T, seen %s the field.", ln.name.c_str(), B, along ? "along" : "across");
    ImGui::TextWrapped("%s", displayable(b).c_str());
    mutedWrapped(z::regimeText(ln, B), 12.0f / 16);
    const Theme th = panelTheme();
    const float s = S(), W = ImGui::GetContentRegionAvail().x / s;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* F = fonts().regular;
    const float fs = 11 * s;
    ImVec2 o = ImGui::GetCursorScreenPos();
    auto P = [&](double x, double y) { return ImVec2(o.x + float(x) * s, o.y + float(y) * s); };
    auto text = [&](const std::string& t0, double x, double y, double align, ImU32 c) {
        const std::string t = displayable(t0);
        const ImVec2 ts = F->CalcTextSizeA(fs, FLT_MAX, 0, t.c_str());
        dl->AddText(F, fs, ImVec2(o.x + float(x) * s - ts.x * float(align), o.y + float(y) * s - F->GetFontBaked(fs)->Ascent), c, t.c_str());
    };
    const Rgb lc = lamColor(ln.nm0);
    const ImU32 lineCol = isVisibleNm(ln.nm0) ? IM_COL32(lc.r, lc.g, lc.b, 255) : U32(th.fg);
    // (1) the components: x = shift in Lorentz units
    double span = 1.5;
    for (const z::Component& c : comps) span = std::max(span, std::fabs(c.shiftCm / lor) * 1.15);
    const double H = 120, base = 100, top = 22;
    auto X = [&](double sh) { return 12 + (sh / lor / span + 1) / 2 * (W - 24); };
    double smax = 0;
    for (const z::Component& c : comps) smax = std::max(smax, z::seenStrength(c, along));
    text("shift from the line (Lorentz units μB B / hc = " + numText(lor, 3) + " cm⁻¹)", 12, 12, 0, U32(th.muted));
    dl->AddLine(P(12, base), P(W - 12, base), U32(th.muted, 0.6f), 1);
    for (int t = -static_cast<int>(span); t <= static_cast<int>(span); t++) {
        const double x = 12 + (t / span + 1) / 2 * (W - 24);
        dl->AddLine(P(x, base), P(x, base + 4), U32(th.muted), 1);
        text(t == 0 ? "0" : (t > 0 ? "+" : "−") + std::to_string(std::abs(t)), x, base + 15, 0.5, U32(th.muted));
    }
    dl->AddLine(P(X(0), top), P(X(0), base), U32(th.muted, 0.35f), 1);   // where the line is without the field
    int seen = 0;
    std::string hover;
    for (const z::Component& c : comps) {
        const double w = z::seenStrength(c, along);
        if (!(w > 1e-12) || !(smax > 0)) continue;
        seen++;
        const double x = X(c.shiftCm), h = (base - top - 10) * w / smax;
        dl->AddRectFilled(P(x - 1.2, base - h), P(x + 1.2, base), lineCol);
        zeemanMark(dl, P(x, base - h - 5), 3.5f * s, c.q, U32(th.fg));
        if (ImGui::IsMouseHoveringRect(P(x - 5, top - 6), P(x + 5, base))) {
            std::snprintf(b, sizeof b, "%s  M %s → %s: shift %+.5g cm⁻¹, %+.5g nm, %+.4f Lorentz units; strength %.4f of the line (seen %s: %.4f)", z::polName(c.q).c_str(),
                          z::mText(c.M2u).c_str(), z::mText(c.M2l).c_str(), c.shiftCm, z::shiftNm(ln, c.shiftCm), c.shiftCm / lor, c.strength, along ? "along" : "across", w);
            hover = b;
        }
    }
    // the legend (marks, not colour alone)
    const double ly = H + 8;
    double lx = 12;
    for (int q : {0, 1, -1}) {
        zeemanMark(dl, P(lx + 4, ly - 4), 3.5f * s, q, U32(th.fg));
        const std::string t = q == 0 ? "π (ΔM = 0)" : q > 0 ? "σ+ (M_u − M_l = +1)" : "σ− (−1)";
        text(t, lx + 12, ly, 0, U32(th.fg));
        lx += 12 + F->CalcTextSizeA(fs, FLT_MAX, 0, displayable(t).c_str()).x / s + 14;
    }
    text(along ? "Along the field: σ only, circularly polarised (σ+ and σ− turn opposite ways); π is not seen." : "Across the field: π and σ, both linearly polarised (π along the field, σ across it).", 12, ly + 16, 0, U32(th.muted));
    if (!hover.empty()) ui::SetTooltip("%s", displayable(hover).c_str());
    ImGui::Dummy(ImVec2(W * s, float(ly + 24) * s));
    // (2) the two levels and their M sublevels
    const std::vector<z::Sub> su = z::sublevels(ln.up, B, z::gsCodata()), sl = z::sublevels(ln.lo, B, z::gsCodata());
    std::vector<const z::Sub*> U, D;
    for (const z::Sub& x : su) if (x.J2 == ln.upJ2) U.push_back(&x);
    for (const z::Sub& x : sl) if (x.J2 == ln.loJ2) D.push_back(&x);
    o = ImGui::GetCursorScreenPos();
    const double H2 = 150, yU = 40, yD = 120, half = 18;   // each level's sublevels drawn within +-half of its own line
    const auto ext = [&](const std::vector<const z::Sub*>& v, double e0) { double m = 1e-30; for (const z::Sub* x : v) m = std::max(m, std::fabs(x->cm - e0)); return m; };
    double e0u = 0, e0d = 0;
    for (std::size_t i = 0; i < ln.up.J2.size(); i++) if (ln.up.J2[i] == ln.upJ2) e0u = ln.up.cm[i];
    for (std::size_t i = 0; i < ln.lo.J2.size(); i++) if (ln.lo.J2[i] == ln.loJ2) e0d = ln.lo.cm[i];
    const double sc = half / std::max(ext(U, e0u), ext(D, e0d));
    const int Mmax = std::max(ln.upJ2, ln.loJ2);
    auto MX = [&](int M2) { return W / 2 + M2 / 2.0 * std::min(46.0, (double(W) - 120) / std::max(1, Mmax + 1)); };
    auto Y = [&](const z::Sub* x, bool up) { return (up ? yU : yD) - (x->cm - (up ? e0u : e0d)) * sc; };
    text("upper " + ln.up.name + " J=" + z::mText(ln.upJ2).substr(z::mText(ln.upJ2)[0] == '+' ? 1 : 0), 12, 12, 0, U32(th.muted));
    text("lower " + ln.lo.name + " J=" + z::mText(ln.loJ2).substr(z::mText(ln.loJ2)[0] == '+' ? 1 : 0), 12, H2 - 6, 0, U32(th.muted));
    for (const z::Component& c : comps) {
        const z::Sub *a = nullptr, *d = nullptr;
        for (const z::Sub* x : U) if (x->M2 == c.M2u) a = x;
        for (const z::Sub* x : D) if (x->M2 == c.M2l) d = x;
        if (!a || !d) continue;
        const bool vis = z::seenStrength(c, along) > 1e-12;
        const ImVec2 pa = P(MX(c.M2u), Y(a, true)), pd = P(MX(c.M2l), Y(d, false));
        dl->AddLine(pa, pd, vis ? lineCol : U32(th.muted, 0.35f), vis ? 1.5f * s : 1.0f);
        zeemanMark(dl, ImVec2((pa.x + pd.x) / 2, (pa.y + pd.y) / 2), 3.0f * s, c.q, vis ? U32(th.fg) : U32(th.muted, 0.5f));
    }
    for (int up = 1; up >= 0; up--)
        for (const z::Sub* x : up ? U : D) {
            const double xm = MX(x->M2), y = Y(x, up == 1);
            dl->AddLine(P(xm - 12, y), P(xm + 12, y), U32(th.fg), 2 * s);
            text(z::mText(x->M2), xm, up ? y - 6 : y + 14, 0.5, U32(th.muted));
        }
    ImGui::Dummy(ImVec2(W * s, float(H2 + 6) * s));
    mutedWrapped("M sublevels: the splitting is drawn enlarged and the gap between the two levels is not to scale. Arrows: every component; faint ones are not seen from here. "
                 "Hover the bars above for each component's shift.", 12.0f / 16);
    mutedWrapped(z::usedText(ln), 12.0f / 16);
    mutedWrapped(z::limitsText(p.Z, p.N, kind), 12.0f / 16);
    std::snprintf(b, sizeof b, "zeemancard comps=%d seen=%d look=%s", static_cast<int>(comps.size()), seen, p.blook.c_str());
    cap(b);   // (for the automatic checks, PL_LOG_CARD)
}

// 0.93.0: hydrogen in the electric field (atom/stark.h), on the Spectrum tab while the field is on: (1) the level diagram, every parabolic state of n = 1 .. starkN
// against the field from 0 to the top of the slider (the n = starkN saddle field), each n in its own band with the shifts on one common enlarged scale (so their
// sizes compare; the gaps between the bands are not to scale), a mark at the field of the moment; (2) the components of the chosen line n_u -> n_l at that field:
// a bar per component at its shift, as tall as its strength |<u| r_q |l>|^2, pi (a square) and sigma (triangles), hover for the numbers.
static void starkCard(AppState& app) {
    namespace st = atom::stark;
    const AtomLab& L = app.atom;
    const AtomParams& p = L.p;
    const double mu = L.starkMu(), F = L.starkFieldAu(), top = st::saddleFieldAu(p.starkN, mu), cmPerH = atom::kHartreeEV / atom::kHcEVnm * 1e7;
    char b[420];
    std::snprintf(b, sizeof b, "Hydrogen in %.4g kV/cm (F = %.4g atomic units, %.3g of the n = %d saddle-point field).", p.efield / 1e5, F, F / top, p.starkN);
    ImGui::TextWrapped("%s", displayable(b).c_str());
    const Theme th = panelTheme();
    const float s = S(), W = ImGui::GetContentRegionAvail().x / s;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* Fo = fonts().regular;
    const float fs = 11 * s;
    ImVec2 o = ImGui::GetCursorScreenPos();
    auto P = [&](double x, double y) { return ImVec2(o.x + float(x) * s, o.y + float(y) * s); };
    auto text = [&](const std::string& t0, double x, double y, double align, ImU32 c) {
        const std::string t = displayable(t0);
        const ImVec2 ts = Fo->CalcTextSizeA(fs, FLT_MAX, 0, t.c_str());
        dl->AddText(Fo, fs, ImVec2(o.x + float(x) * s - ts.x * float(align), o.y + float(y) * s - Fo->GetFontBaked(fs)->Ascent), c, t.c_str());
    };
    // (1) the level diagram. 0.117.0: the levels with the fine structure and the Lamb shift (stark.h fineSet: inside each n, every m_j block solved exactly), so a weak
    // field shifts them with its square; until 0.116.0 the parabolic levels without spin, linear down to F = 0. Worked out again only when the field's range changes.
    const int N = p.starkN;
    const double band = 34, x0 = 44, x1 = W - 12, y0 = 22, H = y0 + band * N + 10;
    constexpr int kPts = 48;
    struct Curve { int n, mj2; st::FineLevel at0; std::vector<double> y; };
    static std::vector<Curve> curves;
    static double keyTop = -1, keyMu = -1;
    static int keyN = -1, keyIso = -1;
    if (keyTop != top || keyMu != mu || keyN != N || keyIso != p.N) {
        keyTop = top; keyMu = mu; keyN = N; keyIso = p.N;
        curves.clear();
        for (int n = 1; n <= N; n++)
            for (int mj2 = 1; mj2 <= 2 * n - 1; mj2 += 2) {                // (m_j and -m_j have the same levels: drawn once)
                const std::size_t first = curves.size();
                for (int i = 0; i <= kPts; i++) {
                    const st::FineSet fs = st::fineSet(n, mj2, top * i / kPts, mu, p.N);
                    for (std::size_t k = 0; k < fs.level.size(); k++) {
                        if (i == 0) curves.push_back(Curve{n, mj2, fs.level[k], {}});
                        curves[first + k].y.push_back(fs.level[k].shiftAu);
                    }
                }
            }
    }
    double big = 1e-30;
    for (const Curve& c : curves) big = std::max(big, std::fabs(c.y.back() - c.y.front()));
    const double half = band * 0.45, sc = half / big;
    text("each n's levels against the field (0 to the n = " + std::to_string(N) + " saddle field), with fine structure; the shifts enlarged alike, the gaps between n not to scale", 12, 12, 0, U32(th.muted));
    std::string hover;
    const auto levelName = [](int n, const st::FineLevel& L) {
        const std::string j = std::to_string(L.twoJ) + "/2";
        return L.paired ? "n = " + std::to_string(n) + ", j = " + j : std::to_string(n) + std::string(1, "spdfg"[L.l]) + j;
    };
    for (int n = 1; n <= N; n++) {
        const double yc = y0 + band * (N - n + 0.5);
        text("n = " + std::to_string(n), 8, yc + 4, 0, U32(th.muted));
        dl->AddLine(P(x0, yc), P(x1, yc), U32(th.muted, 0.25f), 1);
    }
    const double xnow = x0 + (x1 - x0) * F / top;
    // 0.123.0: the levels at this field worked out once per (n, m_j) block (the curves of one block are next to each other), not once per curve: 15 blocks
    // instead of 55 solutions at n = 5 (atom.stark_drag)
    std::vector<double> now;
    int nowN = -1, nowMj2 = -1;
    std::size_t kIn = 0;                                                   // the curve's place in its block
    for (const Curve& c : curves) {
        if (c.n != nowN || c.mj2 != nowMj2) { nowN = c.n; nowMj2 = c.mj2; now = st::fineLevelsAu(c.n, c.mj2, F, mu, p.N); kIn = 0; }
        else kIn++;
        const double yc = y0 + band * (N - c.n + 0.5);
        const bool lowest = c.mj2 == 1;
        ImVec2 prev;
        for (int i = 0; i <= kPts; i++) {
            const ImVec2 pt = P(x0 + (x1 - x0) * i / kPts, yc - (c.y[std::size_t(i)] - c.y.front()) * sc);
            if (i > 0) dl->AddLine(prev, pt, lowest ? U32(th.fg) : U32(th.fg, 0.55f), lowest ? 1.4f * s : 1.0f * s);
            prev = pt;
        }
        if (kIn >= now.size()) continue;
        const double ynow = yc - (now[kIn] - c.y.front()) * sc;
        if (ImGui::IsMouseHoveringRect(P(xnow - 4, ynow - 3), P(xnow + 4, ynow + 3))) {
            std::snprintf(b, sizeof b, "n = %d, m_j = ±%d/2, from %s: shift %+.6g cm⁻¹ at this field from the field-free level (which lies %+.6g cm⁻¹ from the n = %d Bohr level)", c.n, c.mj2,
                          levelName(c.n, c.at0).c_str(), (now[kIn] - c.y.front()) * cmPerH, c.y.front() * cmPerH, c.n);
            hover = b;
        }
    }
    dl->AddLine(P(xnow, y0 - 4), P(xnow, y0 + band * N), U32(th.accent), 1.5f * s);
    text("0", x0, H + 4, 0.5, U32(th.muted));
    text(numText(top * st::fieldUnitVm() / 1e5, 3) + " kV/cm", x1, H + 4, 1, U32(th.muted));
    ImGui::Dummy(ImVec2(W * s, float(H + 12) * s));
    mutedWrapped("Bright lines: m_j = ±1/2; faint lines: |m_j| > 1/2 (m_j and −m_j have the same energy). At this scale the fine structure is too small to see: the panel below shows n = 2 in weak fields.", 12.0f / 16);
    // (1b) 0.117.0: n = 2 in a weak field, 0 to 8 times the field where its largest linear shift equals the fine-structure splitting: the shift turns from quadratic to linear.
    // Dashed: the same levels without the fine structure (the lab before 0.117.0).
    if (N >= 2) {
        const double Fw = 8 * st::fineCrossFieldAu(2), hW = 120;
        std::snprintf(b, sizeof b, "n = 2 in a weak field (0 to %.3g kV/cm): 2s1/2 lies %.4f cm⁻¹ above 2p1/2 (the Lamb shift) and 2p3/2 %.4f cm⁻¹ above that, so the shift starts with the square of the field.",
                      Fw * st::fieldUnitVm() / 1e5, (st::fineOffsetAu(2, 0, 1, p.N) - st::fineOffsetAu(2, 1, 1, p.N)) * cmPerH, (st::fineOffsetAu(2, 1, 3, p.N) - st::fineOffsetAu(2, 0, 1, p.N)) * cmPerH);
        ImGui::TextWrapped("%s", displayable(b).c_str());
        o = ImGui::GetCursorScreenPos();
        struct WCurve { int mj2; std::vector<double> y; };
        // 0.123.0: these curves do not depend on the field shown: worked out again only when the reduced mass or the isotope changes (were 98 solutions every frame)
        static std::vector<WCurve> wc;
        static double lo = 0, hi = 0, wKeyMu = -1;
        static int wKeyN = -1;
        if (wKeyMu != mu || wKeyN != p.N) {
            wKeyMu = mu; wKeyN = p.N;
            wc.clear(); lo = 0; hi = 0;
            for (int mj2 : {1, 3}) {
                std::vector<std::vector<double>> per;
                for (int i = 0; i <= kPts; i++) {
                    const std::vector<double> v = st::fineLevelsAu(2, mj2, Fw * i / kPts, mu, p.N);
                    if (per.empty()) per.resize(v.size());
                    for (std::size_t k = 0; k < v.size() && k < per.size(); k++) { per[k].push_back(v[k] * cmPerH); lo = std::min(lo, v[k] * cmPerH); hi = std::max(hi, v[k] * cmPerH); }
                }
                for (auto& y : per) wc.push_back(WCurve{mj2, y});
            }
            const double lin0 = 3 * Fw / mu * cmPerH;
            lo = std::min(lo, -lin0); hi = std::max(hi, lin0);
        }
        const double lin = 3 * Fw / mu * cmPerH;                          // the no-fine-structure lines: 0 and +-3 F / mu (the second order is far below a pixel here)
        const double wx0 = 44, wx1 = W - 12, wy0 = 10, wy1 = wy0 + hW;
        const auto WY = [&](double cm) { return wy1 - (cm - lo) / (hi - lo) * (wy1 - wy0); };
        const auto WX = [&](int i) { return wx0 + (wx1 - wx0) * i / kPts; };
        dl->AddLine(P(wx0, WY(0)), P(wx1, WY(0)), U32(th.muted, 0.25f), 1);
        for (const double sgn : {-1.0, 0.0, 1.0})                         // dashed
            for (int i = 0; i < kPts; i += 2) dl->AddLine(P(WX(i), WY(sgn * lin * i / kPts)), P(WX(i + 1), WY(sgn * lin * (i + 1) / kPts)), U32(th.muted, 0.7f), 1.0f * s);
        for (const WCurve& c : wc) {
            ImVec2 prev;
            for (int i = 0; i <= kPts && i < static_cast<int>(c.y.size()); i++) {
                const ImVec2 pt = P(WX(i), WY(c.y[std::size_t(i)]));
                if (i > 0) dl->AddLine(prev, pt, c.mj2 == 1 ? U32(th.fg) : U32(th.fg, 0.55f), c.mj2 == 1 ? 1.4f * s : 1.0f * s);
                prev = pt;
            }
        }
        if (F <= Fw) dl->AddLine(P(wx0 + (wx1 - wx0) * F / Fw, wy0 - 2), P(wx0 + (wx1 - wx0) * F / Fw, wy1 + 2), U32(th.accent), 1.5f * s);
        text(numText(hi, 3) + " cm⁻¹", 4, wy0 + 8, 0, U32(th.muted));
        text(numText(lo, 3), 4, wy1, 0, U32(th.muted));
        text("0", wx0, wy1 + 14, 0.5, U32(th.muted));
        text(numText(Fw * st::fieldUnitVm() / 1e5, 3) + " kV/cm", wx1, wy1 + 14, 1, U32(th.muted));
        ImGui::Dummy(ImVec2(W * s, float(wy1 + 20) * s));
        mutedWrapped("Energy from the n = 2 Bohr level. Solid: with the fine structure and the Lamb shift (bright m_j = ±1/2, faint ±3/2). Dashed: without them, as the lab drew it until 0.117.0.", 12.0f / 16);
    }
    // (2) the line's components
    const std::vector<std::pair<int, int>> lines = L.starkLines();
    if (lines.empty()) return;
    const std::pair<int, int> ln = lines[std::size_t(std::max(0, std::min(p.sline, static_cast<int>(lines.size()) - 1)))];
    const std::vector<st::Component> comps = st::lineComponents(ln.first, ln.second, F, mu);
    const double e0 = mu * (0.5 / (ln.second * ln.second) - 0.5 / (ln.first * ln.first)), nm0 = atom::kHcEVnm / (e0 * atom::kHartreeEV);
    std::snprintf(b, sizeof b, "The line n = %d → %d (%.4f nm without the field) split into its components:", ln.first, ln.second, nm0);
    ImGui::TextWrapped("%s", displayable(b).c_str());
    o = ImGui::GetCursorScreenPos();
    double span = 1e-30, smax = 0;
    for (const st::Component& c : comps) { span = std::max(span, std::fabs(c.shiftAu) * cmPerH * 1.15); smax = std::max(smax, c.strength); }
    if (!(F > 0)) span = 1;
    const double base = 100, tp = 22;
    auto X = [&](double cm) { return 12 + (cm / span + 1) / 2 * (W - 24); };
    text("shift from the line, cm⁻¹ (±" + numText(span, 3) + ")", 12, 12, 0, U32(th.muted));
    dl->AddLine(P(12, base), P(W - 12, base), U32(th.muted, 0.6f), 1);
    dl->AddLine(P(X(0), tp), P(X(0), base), U32(th.muted, 0.35f), 1);
    const Rgb lc = lamColor(nm0);
    const ImU32 lineCol = isVisibleNm(nm0) ? IM_COL32(lc.r, lc.g, lc.b, 255) : U32(th.fg);
    int seen = 0;
    for (const st::Component& c : comps) {
        if (!(c.strength > 1e-12 * smax) || !(smax > 0)) continue;
        seen++;
        const double x = X(c.shiftAu * cmPerH), h = (base - tp - 10) * c.strength / smax;
        dl->AddRectFilled(P(x - 1.2, base - h), P(x + 1.2, base), lineCol);
        zeemanMark(dl, P(x, base - h - 5), 3.5f * s, c.q, U32(th.fg));
        if (ImGui::IsMouseHoveringRect(P(x - 4, tp - 6), P(x + 4, base))) {
            std::snprintf(b, sizeof b, "%s %s → %s: shift %+.6g cm⁻¹ (%+.5g nm); strength %.5g a0² of %.5g in the whole line", c.q == 0 ? "π" : c.q > 0 ? "σ+" : "σ−",
                          st::name(c.up).c_str(), st::name(c.lo).c_str(), c.shiftAu * cmPerH, -nm0 * nm0 * c.shiftAu * cmPerH * 1e-7, c.strength, st::fieldFreeStrength(ln.first, ln.second));
            hover = b;
        }
    }
    text("π (Δm = 0): square; σ (Δm = ±1): triangles. Bar height: |⟨u|r_q|l⟩|² (not the polarisation seen from one side).", 12, base + 18, 0, U32(th.muted));
    if (!hover.empty()) ui::SetTooltip("%s", displayable(hover).c_str());
    ImGui::Dummy(ImVec2(W * s, float(base + 26) * s));
    mutedWrapped(st::limitsText(), 12.0f / 16);
    std::snprintf(b, sizeof b, "starkcard F=%.6g N=%d line=%d-%d comps=%d seen=%d fine=%d", F, N, ln.first, ln.second, static_cast<int>(comps.size()), seen, static_cast<int>(curves.size()));
    cap(b);   // (for the automatic checks, PL_LOG_CARD)
}

// 0.93.0: the ground level's hyperfine sublevels against the magnetic field (the Breit-Rabi formula, atom/breit_rabi.h), for the five atoms it has values for
static void breitRabiCard(AppState& app) {
    namespace br = atom::breitrabi;
    const AtomLab& L = app.atom;
    const br::GroundState* g = br::find(L.p.Z, L.p.N);
    if (!g) return;
    const auto half = [](int two) { return two % 2 == 0 ? std::to_string(two / 2) : std::to_string(two) + "/2"; };   // 2F or 2m_F as "1" or "3/2"
    const double B = L.p.bfield, bTop = std::max(4 * br::bOfX(*g, 1), 1.15 * B), dE = br::splittingHz(*g);
    char b[320];
    std::snprintf(b, sizeof b, "%s: F = %s and %s, %.10g MHz apart at zero field; x = 1 at %.4g mT. Field now %.4g T (x = %.4g).", g->name, half(g->twoI + 1).c_str(), half(g->twoI - 1).c_str(),
                  dE / 1e6, br::bOfX(*g, 1) * 1e3, B, br::xOf(*g, B));
    ImGui::TextWrapped("%s", displayable(b).c_str());
    const Theme th = panelTheme();
    const float s = S(), W = ImGui::GetContentRegionAvail().x / s;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* Fo = fonts().regular;
    const float fs = 11 * s;
    const ImVec2 o = ImGui::GetCursorScreenPos();
    auto P = [&](double x, double y) { return ImVec2(o.x + float(x) * s, o.y + float(y) * s); };
    auto text = [&](const std::string& t0, double x, double y, double align, ImU32 c) {
        const std::string t = displayable(t0);
        const ImVec2 ts = Fo->CalcTextSizeA(fs, FLT_MAX, 0, t.c_str());
        dl->AddText(Fo, fs, ImVec2(o.x + float(x) * s - ts.x * float(align), o.y + float(y) * s - Fo->GetFontBaked(fs)->Ascent), c, t.c_str());
    };
    const int steps = 96;
    double eMax = 1e-30;
    for (const br::Sub& q : br::formula(*g, bTop)) eMax = std::max(eMax, std::fabs(q.eHz));
    eMax = std::max(eMax, dE * 0.6);
    const double x0 = 56, x1 = W - 12, y0 = 22, Hh = 200, yc = y0 + Hh / 2;
    auto X = [&](double bb) { return x0 + (x1 - x0) * bb / bTop; };
    auto Y = [&](double e) { return yc - e / eMax * Hh / 2; };
    text("E / h of every sublevel against the field, GHz (0 at the zero-field centre)", 12, 12, 0, U32(th.muted));
    dl->AddLine(P(x0, y0), P(x0, y0 + Hh), U32(th.muted, 0.6f), 1);
    dl->AddLine(P(x0, yc), P(x1, yc), U32(th.muted, 0.25f), 1);
    text(numText(eMax / 1e9, 3), x0 - 4, y0 + 4, 1, U32(th.muted));
    text(numText(-eMax / 1e9, 3), x0 - 4, y0 + Hh, 1, U32(th.muted));
    std::string hover;
    const std::vector<br::Sub> now = br::formula(*g, B);
    for (std::size_t k = 0; k < now.size(); k++) {
        const br::Sub& q0 = now[k];
        const ImU32 c = q0.twoF == g->twoI + 1 ? U32(th.fg) : U32(th.accent);
        ImVec2 prev;
        for (int i = 0; i <= steps; i++) {
            const double bb = bTop * i / steps;
            const ImVec2 pt = P(X(bb), Y(br::formulaHz(*g, q0.twoF, q0.twoM, bb)));
            if (i > 0) dl->AddLine(prev, pt, c, 1.2f * s);
            prev = pt;
        }
        const double yn = Y(q0.eHz), xn = X(B);
        if (ImGui::IsMouseHoveringRect(P(xn - 5, yn - 3), P(xn + 5, yn + 3))) {
            std::snprintf(b, sizeof b, "F = %s, m_F = %s%s: E/h = %+.9g MHz at %.4g T (low-field g_F = %.6g)", half(q0.twoF).c_str(), q0.twoM > 0 ? "+" : q0.twoM < 0 ? "−" : "", half(std::abs(q0.twoM)).c_str(), q0.eHz / 1e6, B, br::gF(*g, q0.twoF));
            hover = b;
        }
    }
    dl->AddLine(P(X(B), y0 - 4), P(X(B), y0 + Hh), U32(th.accent), 1.5f * s);
    text("0", x0, y0 + Hh + 14, 0.5, U32(th.muted));
    text(numText(bTop * 1e3, 3) + " mT", x1, y0 + Hh + 14, 1, U32(th.muted));
    if (!hover.empty()) ui::SetTooltip("%s", displayable(hover).c_str());
    ImGui::Dummy(ImVec2(W * s, float(y0 + Hh + 22) * s));
    // the check the lab can show: the formula against the exact 2 x 2 diagonalisation, at this field
    const std::vector<br::Sub> dg = br::diagonalise(*g, B);
    double worst = 0;
    for (std::size_t k = 0; k < now.size() && k < dg.size(); k++) worst = std::max(worst, std::fabs(now[k].eHz - dg[k].eHz));
    std::snprintf(b, sizeof b, "Upper F: plain lines; lower F: coloured. The Breit-Rabi formula and the Hamiltonian diagonalised agree here to %.3g Hz. "
                  "Clock transition (m_F = 0 to 0) shift at small fields: %.6g Hz/G².", worst, br::clockShiftHzPerT2(*g) * 1e-8);
    mutedWrapped(b, 12.0f / 16);
    mutedWrapped(br::limitsText() + " Values: " + g->source + ".", 12.0f / 16);
    std::snprintf(b, sizeof b, "brcard Z=%d N=%d B=%.6g subs=%d worst=%.3g", L.p.Z, L.p.N, B, static_cast<int>(now.size()), worst);
    cap(b);   // (for the automatic checks, PL_LOG_CARD)
}

// ---------------------------------------------------------------- the panel
// 0.16 stage 1a: the lab's own light spectrum (what the Dirac setting changes): the explanation, the picture, its note and, with Dirac On, the level rows. The old panel and the new UI's data sheet (Spectrum tab) call this one function.
static void labSpectrumCard(AppState& app) {
    const AtomLab& L = app.atom;
    const AtomParams& p = L.p;
    mutedWrapped(diracExplain(), 12.0f / 16);
    if (p.dirac == "On") mutedWrapped(diracOnNote(p.Z), 12.0f / 16);
    spectrumPicture(p.Z, p.N, L.s.lines, p.dirac == "On");
    mutedWrapped(atom::spectralColourText(), 12.0f / 16);   // 0.52.1
    ImGui::PushTextWrapPos(0);
    richText(spectrumNote(p.Z, p.N, p.dirac == "On"), true, 12.0f / 16, 0);
    ImGui::PopTextWrapPos();
    if (p.dirac == "On") {   // the split levels, in words (binding energies, eV; j = total angular momentum)
        mutedWrapped("The Dirac levels of this atom (binding energy; the same energy for every subshell named on one row):", 12.0f / 16);
        for (const std::string& r : diracLevelRows(p.Z, p.N)) mutedWrapped(r, 12.0f / 16);
    }
    mutedWrapped(atom::hfs::groundText(p.Z, p.N), 12.0f / 16);   // 0.31: hyperfine structure (atom/hfs.h)
}

// ---- stage 5f: the subject card and the data sheet of the Atom Lab ----
std::vector<std::string> atomPlainLines(const std::string& html) {
    std::vector<std::string> out;
    std::string cur;
    const auto flush = [&] {
        std::string t, d = app::decodeHtmlEntities(cur);
        bool sp = true;
        for (char c : d) { const bool w = c == ' ' || c == '\n' || c == '\t' || c == '\r'; if (w) { if (!sp) t += ' '; sp = true; } else { t += c; sp = false; } }
        while (!t.empty() && t.back() == ' ') t.pop_back();
        if (!t.empty()) out.push_back(t);
        cur.clear();
    };
    for (std::size_t i = 0; i < html.size();) {
        if (html[i] == '<') {
            const std::size_t e = html.find('>', i);
            if (e == std::string::npos) break;
            const std::string tag = html.substr(i + 1, e - i - 1);
            if (tag == "/div" || tag == "/p" || tag == "br" || tag == "br/" || tag == "div" || tag == "p") flush();
            i = e + 1;
        } else cur += html[i++];
    }
    flush();
    return out;
}

AtomSubject atomSubject(const AppState& app) {
    const AtomLab& L = app.atom;
    const int Z = L.p.Z, N = L.p.N;
    AtomSubject a;
    a.name = std::string(name(Z)) + "-" + std::to_string(Z + N);
    const std::vector<std::string> chips = elementChips(Z);
    a.kind = chips.empty() ? std::string() : chips[0];
    a.keyValue = std::to_string(Z);
    a.keyCaption = std::string("atomic number · ") + (Z == 1 ? "1 proton" : std::to_string(Z) + " protons");   // (0.22 stage 6: was a bare "proton" under the number)
    a.values.push_back({"Neutrons", std::to_string(N)});
    a.values.push_back({"Nucleons", std::to_string(Z + N)});
    for (std::size_t i = 0; i < chips.size(); i++) a.values.push_back({"", chips[i]});   // (the kind, e.g. "nonmetal", now under the numbers, not above them)
    a.isotope = isotopeLine(Z, N);
    a.valuesTab.push_back(name(Z));
    for (const std::string& c : chips) a.valuesTab.push_back(c);
    if (!familyNote(Z).empty()) for (const std::string& l : atomPlainLines(familyNote(Z))) a.valuesTab.push_back(l);
    for (const std::string& l : atomPlainLines("<b>Where you meet it:</b> " + everyday(Z))) a.valuesTab.push_back(l);
    for (const std::string& l : atomPlainLines(factsLinesHtml(Z))) a.valuesTab.push_back(l);
    const Temp& t = tempData(Z);
    if (!(std::isnan(t.melt) && std::isnan(t.boil))) {
        for (const std::string& l : atomPlainLines(factsNotesHtml(Z))) a.valuesTab.push_back(l);
        for (const std::string& l : atomPlainLines(kFactsFootnote)) a.valuesTab.push_back(l);
    }
    for (const auto& h : decayHistory(L.chain, Z, N)) a.decayTab.push_back(h.second);
    a.hint = L.hint();
    return a;
}

// 0.15 stage 5h: the data sheet's tabs for the old panel's last cards. A card is listed exactly when the old panel draws it for this subject and view (atomPanelContents: the radial graph only
// in a cloud view that is not the chart; the others always). The sheet calls the very same card functions, so the words, the graphs and their numbers are the old panel's own.
std::vector<AtomSheetCard> atomSheetCards(const AppState& app) {
    std::vector<AtomSheetCard> v{{"spectrum", "Spectrum"}, {"lifetimes", "Lifetimes"}, {"size", "Nuclear size"}, {"temperature", "Temperature"}};
    if ((app.atom.p.view != "Orbit" || app.atom.manyOn()) && !app.atom.chartOn()) v.push_back({"radial", "Radial"});   // (0.39.1: the shells' graph in the Orbit view too)
    return v;
}

void atomSheetCard(AppState& app, const std::string& id) {
    const AtomLab& L = app.atom;
    const float body = sh::px(sh::Type::Body), have = 12.0f / 16 * ImGui::GetFontSize(), k = std::max(1.0f, body / have);   // the cards' small text (12 / 16 of the font) is drawn at Body size or larger, never smaller
    ImGuiStyle& st = ImGui::GetStyle();
    const float keep = st.FontSizeBase;
    st.FontSizeBase = keep * k;
    ImGui::PushFont(nullptr, keep * k);
    if (id == "spectrum") {
        if (L.p.bfield > 0) {                                  // 0.54.0: the line the field splits, first (with the field at 0 the tab is as before)
            cardRun("zeeman", [&] { zeemanCard(app); });
            ImGui::SeparatorText("Spectrum without the field");
        }
        if (L.p.efield > 0 && L.starkOk()) {                   // 0.93.0: hydrogen's levels and line in the electric field
            cardRun("stark", [&] { starkCard(app); });
            ImGui::SeparatorText("Spectrum without the field");
        }
        cardRun("spectrum", [&] { realSpectrumCard(L.p.Z, L.p.N, L.p.dirac == "On"); });
        if (atom::breitrabi::find(L.p.Z, L.p.N)) {              // 0.93.0: the ground level's hyperfine sublevels in the magnetic field
            ImGui::SeparatorText("Ground level in a magnetic field");
            cardRun("breitrabi", [&] { breitRabiCard(app); });
        }
        ImGui::SeparatorText("Light spectrum");   // 0.16 stage 1a: the lab's own spectrum, below the NIST card (the old panel's "Light spectrum" section)
        cardRun("labspectrum", [&] { labSpectrumCard(app); });
    }
    else if (id == "lifetimes") cardRun("lifetimes", [&] { lifetimeCard(app); });
    else if (id == "size") cardRun("size", [&] { nuclearSizeCard(app); });
    else if (id == "temperature") cardRun("temperature", [&] { temperatureCard(app); });
    else if (id == "radial") cardRun("radial", [&] { radialCard(L); });
    ImGui::PopFont();
    st.FontSizeBase = keep;
}


}  // namespace ui
