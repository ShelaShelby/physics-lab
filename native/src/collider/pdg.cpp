// 0.104.0: the Collider Lab's particle table (see pdg.h for the sources). Each number has its source line in native/data/collider/*.extract.txt;
// quotes() names that line, and tests/test_collider.cpp reads it and checks the number here against it.
#include "collider/pdg.h"

#include <cstdlib>

namespace collider {

namespace {

// The lab's decays. Fractions: PDG 2025 summary tables (the extract's block named in the comment). Only these modes are made; the lab picks among
// them in proportion to their measured fractions (modesShare says how much of all decays they are).
std::vector<Particle> makeTable() {
    std::vector<Particle> t;
    const auto add = [&](Particle p) { double s = 0; for (const Mode& m : p.modes) s += m.br; p.modesShare = s; t.push_back(p); };
    // leptons
    add({kElectron, "electron", "e⁻", "e⁺", -1, kMe, 0, 0, Kind::Electron, {}, 0});                       // CODATA 2022 (the MC table has the 2018 value)
    add({kNuE, "electron neutrino", "νₑ", "ν̄ₑ", 0, 0, 0, 0, Kind::Neutrino, {}, 0});                      // mass: only upper limits are measured; 0 in the lab
    add({kMuon, "muon", "μ⁻", "μ⁺", -1, 1.056583755e-1, 2.9959836e-19, 2.1969811e-6, Kind::Muon,          // mc.13; mu.life
         {{1.0, 3, {kElectron, -kNuE, kNuMu}, 1}}, 0});                                                     // mu.br.enunu: "≈ 100%"
    add({kNuMu, "muon neutrino", "ν_μ", "ν̄_μ", 0, 0, 0, 0, Kind::Neutrino, {}, 0});
    add({kTau, "tau", "τ⁻", "τ⁺", -1, 1.77693, 2.267e-12, 290.3e-15, Kind::Tau,                            // mc.15; tau.life
         {{0.1737, 3, {kMuon, -kNuMu, kNuTau}, 1},                                                          // tau.br.mununu
          {0.1785, 3, {kElectron, -kNuE, kNuTau}, 1},                                                       // tau.br.enunu
          {0.1082, 2, {-kPiPlus, kNuTau, 0}, 0},                                                            // tau.br.pinu
          {0.2549, 3, {-kPiPlus, kPi0, kNuTau}, 2}}, 0});                                                   // tau.br.pipi0nu (0.118.0: the rho(770)'s shape in m(pi pi0))
    // (the other 28.5 % of tau decays, mostly three pions and K modes, are not made: the lab picks among these four in proportion to their fractions)
    add({kNuTau, "tau neutrino", "ν_τ", "ν̄_τ", 0, 0, 0, 0, Kind::Neutrino, {}, 0});
    // gauge bosons
    add({kPhoton, "photon", "γ", "", 0, 0, 0, 0, Kind::Photon, {}, 0});
    add({kZ, "Z boson", "Z⁰", "", 0, 91.1880, 2.4955, 0, Kind::Boson, {}, 0});                             // mc.23
    add({kW, "W boson", "W⁺", "W⁻", 1, 80.369, 2.14, 0, Kind::Boson, {}, 0});                              // mc.24 (in the table only: the lab makes no W)
    // mesons
    add({kPi0, "neutral pion", "π⁰", "", 0, 1.349768e-1, 7.81e-9, 8.43e-17, Kind::NeutralHadron,           // mc.111; pi0.life
         {{0.98823, 2, {kPhoton, kPhoton, 0}, 0}}, 0});                                                     // pi0.br.gg
    add({kPiPlus, "charged pion", "π⁺", "π⁻", 1, 1.3957039e-1, 2.5284e-17, 2.6033e-8, Kind::ChargedHadron,   // mc.211; pi.life
         {{0.9998770, 2, {-kMuon, kNuMu, 0}, 0}}, 0});                                                      // pi.br.munu
    add({kRhoPlus, "rho(770) meson", "ρ⁺", "ρ⁻", 1, 7.7511e-1, 1.491e-1, 0, Kind::Resonance, {}, 0});        // mc.213 (0.118.0: only its shape in tau -> pi pi0 nu; never made)
    add({kKL, "long-lived neutral kaon", "K⁰L", "", 0, 4.97611e-1, 1.287e-17, 5.116e-8, Kind::NeutralHadron,   // mc.130; KL.life
         {{0.4055 / 2, 3, {-kPiPlus, -kElectron, kNuE}, 0}, {0.4055 / 2, 3, {kPiPlus, kElectron, -kNuE}, 0},   // KL.br.pienu (the sum of both charges, split equally)
          {0.2704 / 2, 3, {-kPiPlus, -kMuon, kNuMu}, 0}, {0.2704 / 2, 3, {kPiPlus, kMuon, -kNuMu}, 0},           // KL.br.pimunu
          {0.1952, 3, {kPi0, kPi0, kPi0}, 0},                                                               // KL.br.3pi0
          {0.1254, 3, {kPiPlus, -kPiPlus, kPi0}, 0}}, 0});                                                  // KL.br.pipipi0
    add({kKS, "short-lived neutral kaon", "K⁰S", "", 0, 4.97611e-1, 7.3508e-15, 0.8954e-10, Kind::NeutralHadron,   // mc.310; KS.life (assuming CPT)
         {{0.6920, 2, {kPiPlus, -kPiPlus, 0}, 0}, {0.3069, 2, {kPi0, kPi0, 0}, 0}}, 0});                    // KS.br.pipi, KS.br.pi0pi0
    add({kKPlus, "charged kaon", "K⁺", "K⁻", 1, 4.93677e-1, 5.317e-17, 1.2380e-8, Kind::ChargedHadron,       // mc.321; K.life
         {{0.6356, 2, {-kMuon, kNuMu, 0}, 0}, {0.2067, 2, {kPiPlus, kPi0, 0}, 0}}, 0});                     // K.br.munu, K.br.pipi0
    add({kPhi, "phi meson", "φ(1020)", "", 0, 1.019460, 4.249e-3, 0, Kind::Resonance,                     // mc.333
         {{0.499, 2, {kKPlus, -kKPlus, 0}, 0}, {0.336, 2, {kKL, kKS, 0}, 0}}, 0});                          // phi.br.KK, phi.br.KLKS
    add({kD0, "D0 meson", "D⁰", "D̄⁰", 0, 1.86484, 1.604e-12, 0, Kind::Resonance, {}, 0});                 // mc.421 (0.118.0: only its mass, the c quark's threshold)
    add({kBPlus, "B+ meson", "B⁺", "B⁻", 1, 5.27941, 4.018e-13, 0, Kind::Resonance, {}, 0});               // mc.521 (0.118.0: only its mass, the b quark's threshold)
    add({kJpsi, "J/psi", "J/ψ", "", 0, 3.096900, 9.26e-5, 0, Kind::Resonance,                              // mc.443
         {{0.05971, 2, {-kElectron, kElectron, 0}, 0}, {0.05961, 2, {-kMuon, kMuon, 0}, 0}}, 0});            // jpsi.br.ee, jpsi.br.mumu
    add({kUpsilon, "Upsilon(1S)", "Υ(1S)", "", 0, 9.46040, 5.40e-5, 0, Kind::Resonance,                    // mc.553
         {{0.0260, 2, {-kTau, kTau, 0}, 0}, {0.0239, 2, {-kElectron, kElectron, 0}, 0}, {0.0248, 2, {-kMuon, kMuon, 0}, 0}}, 0});   // ups.br.*
    // baryon
    add({kProton, "proton", "p", "p̄", 1, kMp, 0, 0, Kind::ChargedHadron, {}, 0});                          // CODATA 2022 (the MC table has the 2018 value)
    return t;
}

}  // namespace

const std::vector<Particle>& table() { static const std::vector<Particle> t = makeTable(); return t; }

const Particle* find(int id) {
    const int a = std::abs(id);
    for (const Particle& p : table()) if (p.id == a) return &p;
    return nullptr;
}
bool selfConjugate(int id) { const Particle* p = find(id); return p && p->antiSymbol[0] == 0; }
int conjugate(int id) { return selfConjugate(id) ? id : -id; }
int charge(int id) { const Particle* p = find(id); return p ? (id < 0 ? -p->charge : p->charge) : 0; }
double mass(int id) { const Particle* p = find(id); return p ? p->mass : 0; }
const char* symbol(int id) { const Particle* p = find(id); return !p ? "?" : (id < 0 && p->antiSymbol[0]) ? p->antiSymbol : p->symbol; }
std::string name(int id) {
    const Particle* p = find(id);
    if (!p) return "unknown";
    if (id < 0 && p->kind == Kind::Neutrino) { std::string s = p->name; return s.replace(s.find("neutrino"), 8, "antineutrino"); }
    return p->name;
}
Kind kind(int id) { const Particle* p = find(id); return p ? p->kind : Kind::Photon; }
bool stable(int id) { const Particle* p = find(id); return !p || p->modes.empty(); }
double meanLife(int id) {
    const Particle* p = find(id);
    if (!p) return 0;
    if (p->life > 0) return p->life;
    return p->width > 0 ? kHbarGeVs / p->width : 0.0;             // from the width (the resonances, W and Z); 0 for a stable particle
}
double cTau(int id) { return kC * meanLife(id); }

// The line each number is copied from (file under native/data/collider, the block's label, the value, how to read the line)
const std::vector<Quote>& quotes() {
    static const std::vector<Quote> q = {
        {"pdg2025_mass_width.extract.txt", "mc.13", 1.056583755e-1, -1}, {"pdg2025_mass_width.extract.txt", "mc.13", 2.9959836e-19, -2},
        {"pdg2025_mass_width.extract.txt", "mc.15", 1.77693, -1}, {"pdg2025_mass_width.extract.txt", "mc.15", 2.267e-12, -2},
        {"pdg2025_mass_width.extract.txt", "mc.23", 91.1880, -1}, {"pdg2025_mass_width.extract.txt", "mc.23", 2.4955, -2},
        {"pdg2025_mass_width.extract.txt", "mc.24", 80.369, -1}, {"pdg2025_mass_width.extract.txt", "mc.24", 2.14, -2},
        {"pdg2025_mass_width.extract.txt", "mc.111", 1.349768e-1, -1}, {"pdg2025_mass_width.extract.txt", "mc.111", 7.81e-9, -2},
        {"pdg2025_mass_width.extract.txt", "mc.211", 1.3957039e-1, -1}, {"pdg2025_mass_width.extract.txt", "mc.211", 2.5284e-17, -2},
        {"pdg2025_mass_width.extract.txt", "mc.130", 4.97611e-1, -1}, {"pdg2025_mass_width.extract.txt", "mc.130", 1.287e-17, -2},
        {"pdg2025_mass_width.extract.txt", "mc.310", 4.97611e-1, -1}, {"pdg2025_mass_width.extract.txt", "mc.310", 7.3508e-15, -2},
        {"pdg2025_mass_width.extract.txt", "mc.321", 4.93677e-1, -1}, {"pdg2025_mass_width.extract.txt", "mc.321", 5.317e-17, -2},
        {"pdg2025_mass_width.extract.txt", "mc.333", 1.019460, -1}, {"pdg2025_mass_width.extract.txt", "mc.333", 4.249e-3, -2},
        {"pdg2025_mass_width.extract.txt", "mc.443", 3.096900, -1}, {"pdg2025_mass_width.extract.txt", "mc.443", 9.26e-5, -2},
        {"pdg2025_mass_width.extract.txt", "mc.553", 9.46040, -1}, {"pdg2025_mass_width.extract.txt", "mc.553", 5.40e-5, -2},
        {"pdg2025_mass_width.extract.txt", "mc.213", 7.7511e-1, -1}, {"pdg2025_mass_width.extract.txt", "mc.213", 1.491e-1, -2},
        {"pdg2025_mass_width.extract.txt", "mc.421", 1.86484, -1}, {"pdg2025_mass_width.extract.txt", "mc.521", 5.27941, -1},
        {"pdg2025_leptons.extract.txt", "mu.life", 2.1969811e-6, 0}, {"pdg2025_leptons.extract.txt", "mu.br.enunu", 1.0, 3},
        {"pdg2025_leptons.extract.txt", "tau.life", 290.3e-15, 0}, {"pdg2025_leptons.extract.txt", "tau.br.mununu", 0.1737, 0},
        {"pdg2025_leptons.extract.txt", "tau.br.enunu", 0.1785, 0}, {"pdg2025_leptons.extract.txt", "tau.br.pinu", 0.1082, 0},
        {"pdg2025_leptons.extract.txt", "tau.br.pipi0nu", 0.2549, 0},
        {"pdg2025_mesons.extract.txt", "pi.life", 2.6033e-8, 0}, {"pdg2025_mesons.extract.txt", "pi.br.munu", 0.9998770, 0},
        {"pdg2025_mesons.extract.txt", "pi0.life", 8.43e-17, 0}, {"pdg2025_mesons.extract.txt", "pi0.br.gg", 0.98823, 0},
        {"pdg2025_mesons.extract.txt", "K.life", 1.2380e-8, 0}, {"pdg2025_mesons.extract.txt", "K.br.munu", 0.6356, 0},
        {"pdg2025_mesons.extract.txt", "K.br.pipi0", 0.2067, 0}, {"pdg2025_mesons.extract.txt", "KS.life", 0.8954e-10, 0},
        {"pdg2025_mesons.extract.txt", "KS.br.pi0pi0", 0.3069, 0}, {"pdg2025_mesons.extract.txt", "KS.br.pipi", 0.6920, 0},
        {"pdg2025_mesons.extract.txt", "KL.life", 5.116e-8, 0}, {"pdg2025_mesons.extract.txt", "KL.br.pienu", 0.4055, 0},
        {"pdg2025_mesons.extract.txt", "KL.br.pimunu", 0.2704, 0}, {"pdg2025_mesons.extract.txt", "KL.br.3pi0", 0.1952, 0},
        {"pdg2025_mesons.extract.txt", "KL.br.pipipi0", 0.1254, 0}, {"pdg2025_mesons.extract.txt", "phi.br.KK", 0.499, 0},
        {"pdg2025_mesons.extract.txt", "phi.br.KLKS", 0.336, 0}, {"pdg2025_mesons.extract.txt", "phi.br.ee", 2.964e-4, 0},
        {"pdg2025_mesons.extract.txt", "jpsi.br.ee", 0.05971, 0}, {"pdg2025_mesons.extract.txt", "jpsi.br.mumu", 0.05961, 0},
        {"pdg2025_mesons.extract.txt", "ups.br.tautau", 0.0260, 0}, {"pdg2025_mesons.extract.txt", "ups.br.ee", 0.0239, 0},
        {"pdg2025_mesons.extract.txt", "ups.br.mumu", 0.0248, 0},
        {"pdg2025_constants.extract.txt", "GF", kGF, 1}, {"pdg2025_constants.extract.txt", "sw2.eff", kSin2Eff, 2},
    };
    return q;
}

}  // namespace collider
