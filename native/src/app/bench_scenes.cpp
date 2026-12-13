#include "app/bench_scenes.h"

#include "app/bench.h"
#include "atom/atom_bench.h"

namespace app {

const std::vector<BenchSceneText>& benchSceneTexts() {
    static const std::vector<BenchSceneText> v = [] {
        std::vector<BenchSceneText> v;
        const auto add = [&](bool hard, const char* id, BenchKind kind, int which, const char* name, const char* what, const char* twin = "") {
            v.push_back({id, name, what, kind, which, twin, hard});
        };
        // ---- Hard scenes: the default run, in the order they run (0.83.0: only scenes near the limit, the owner's rule of 24 Nov 2026: DECISIONS.md) ----
        add(true, "blackhole.real_move", BenchKind::BlackHole, -1, "Black Hole Lab, the spinning hole's sky and disc while the view moves",
            "A feeding hole spinning at 0.9, seen from 20 GM/c\xC2\xB2, 10\xC2\xB0 above its disc, a 90\xC2\xB0 view, our sky, Real look with the glare: the camera turns, tilts "
            "and comes closer (0.65 s each, with rests), then the same at spin 0 going back. The sky and disc per pixel on the graphics card where its check passed.");
        add(true, "blackhole.extreme", BenchKind::BlackHoleExtreme, -1, "Black Hole Lab, the top spin, the closest distance and the widest view",
            "A feeding hole, Real look: the spin dragged from 0 to 0.99 (the control's top) and back, then at 0.99 the camera at 2.2 GM/c\xC2\xB2 (the closest the control allows) "
            "with a 360\xC2\xB0 view (the widest), turning and tilting.");
        add(true, "blackhole.all_light", BenchKind::BlackHoleAllLight, -1, "Black Hole Lab, Light: All light on the spinning hole while the view moves",
            "A feeding hole spinning at 0.9 with its disc out to 2000 GM/c\xC2\xB2, Real look, Light: All light, from 20 GM/c\xC2\xB2 with a 90\xC2\xB0 view (the hardest of "
            "five views tried, REPORT 0.58.0): the camera turns round the axis and tilts through the disc's plane and back, as a drag does. The sky and disc per pixel on "
            "the graphics card where its check passed.");
        add(true, "blackhole.circle_spin", BenchKind::BlackHoleCircleSpin, -1, "Black Hole Lab, circling the spinning hole and its disc as a user drags, with the glide",
            "A feeding hole spinning at 0.9, Real, the disc on, a 45\xC2\xB0 view, at the closest distance where the shadow does not fill the picture: dragged "
            "round 2 rad a second and up or down through the disc's plane for 0.6 s, then let go to glide 0.6 s, over and over. Each tilt needs new light paths.");
        add(true, "atom.nucleus_zoom", BenchKind::Atom, atom::kBenchFullZoomScene, "Atom Lab, the nucleus at full zoom, the camera turning",
            "lawrencium-266, Orbit view, Accurate quarks, + Sea, Nucleons, the largest zoom (x10,000,000; log10 7), the camera turning 0.15 rad every frame as a fast drag does.");
        add(true, "atom.nucleon", BenchKind::Atom, 2, "Atom Lab, one nucleon",
            "uranium-238, Accurate quarks, + Sea detail, zoomed all the way into the first nucleon: its quarks and the sea, drawn every frame.");
        add(true, "ui.settings_open", BenchKind::UiSettingsOpen, -1, "Panels, Settings over the heaviest Orbit view, Pick a body open and scrolled",
            "The heaviest Orbit view (orbit.heaviest) with the Settings page open over it, and the Controls panel's Pick a body list open and scrolled down and up.");
        add(true, "atom.side_all_glow", BenchKind::Atom, atom::kBenchSideAll, "Atom Lab, the side view with every electron, Glow",
            "oganesson-294, every electron, Whole atom, Shells enlarged, Cloud (the side view), Glow, Ultra (240,000 dots), zoom -0.5, zoomed in to +0.5 and back as a wheel does.");
        // 0.83.0: the new hard scenes (the owner's job of 24 Nov 2026; atom.bfield_drag was dropped: a field change remakes nothing heavy, REPORT 0.83.0)
        add(true, "blackhole.dolly_spin", BenchKind::BlackHoleDolly, -1, "Black Hole Lab, the wheel moving the camera in and out at spin 0.9",
            "A feeding hole spinning at 0.9, the disc on, Real: the wheel turned a notch every 0.06 s, the camera moving in eased steps with the glide from 1000 "
            "GM/c\xC2\xB2 (the farthest) to 2.2 (the closest) and back, over and over. Every step needs new light paths.");
        add(true, "blackhole.everything", BenchKind::BlackHoleEverything, -1, "Black Hole Lab, every heavy option at once, turning",
            "A feeding hole at spin 0.99, Real, the disc out to 2000 GM/c\xC2\xB2, the streaks and the clump at the fastest rate (10^7), the camera at 2.2 GM/c\xC2\xB2 "
            "(the closest) with a 360\xC2\xB0 view (the widest), the eye's glare (heavier here than All light, REPORT 0.83.0), turning 0.15 rad a second.");
        add(true, "orbit.saturn_real_fast", BenchKind::OrbitSaturnRealFast, -1, "Orbit Lab, a fly-by of Saturn with Real physics at the fastest time",
            "orbit.flyby (Saturn followed from the closest zoom, every extra on, Stars Full with constellations) with Planet physics Real, relativity on and the "
            "fastest time; the camera turning 0.5 rad a second and tilting through the ring plane.");
        add(true, "atom.emit_all", BenchKind::Atom, atom::kBenchEmitAll, "Atom Lab, Emit and Absorb in turn with every electron",
            "The heaviest atom with level clouds (radium-226), Cloud 3D, every electron, Shells enlarged, Glow, Ultra, zoom 0: Emit and Absorb pressed in turn every "
            "0.5 s; a jump still in flight is ended and an absorbed photon lands at once, so each press starts a jump. The camera turning 0.8 rad a second.");
        add(true, "atom.stark_drag", BenchKind::Atom, atom::kBenchStarkDrag, "Atom Lab, the electric field dragged at n = 5",
            "Hydrogen-1, Cloud 3D, 5s as the parabolic state (4, 0, 0) (its dots made on the card), Glow, Ultra, zoom 0, levels up to n = 5: the field "
            "slider moves from 0 to its top (the saddle-point field of n = 5) and back every 240 frames. The data sheet open on Spectrum draws the Stark levels "
            "and lines each frame. The camera turning 0.8 rad a second.");
        add(true, "atom.rabi_pulse", BenchKind::Atom, atom::kBenchRabiPulse, "Atom Lab, Laser pulse (Rabi) on hydrogen, the laser's strength dragged",
            "Hydrogen-1, Cloud 3D, Laser pulse (Rabi) on 1s \xE2\x86\x94 2p (m = 0), Glow, Ultra (48,000 dots), zoom 0, Spontaneous decay on, the laser held on: its "
            "strength (Omega) moves from 0 to its top (20 Gamma) and back every 240 frames, as a slider drag. Every frame a new density matrix thins and colours every "
            "dot (on the graphics card where its check passed). The camera turning 0.8 rad a second.");
        add(true, "ui.settings_over_blackhole", BenchKind::UiSettingsOverBlackHole, -1, "Panels, Settings over the Black Hole Lab's moving gas, scrolled",
            "blackhole.moving_gas's view (spin 0.9, the streaks and the clump at the fastest rate, 10 GM/c\xC2\xB2, 60\xC2\xB0, turning) with the Settings page open "
            "over it and scrolled down and up every 2.6 s. The picture keeps drawing behind Settings.");
        add(true, "ui.resize_blackhole", BenchKind::UiResizeBlackHole, -1, "Panels, the window resized over the Black Hole Lab",
            "A feeding hole spinning at 0.9, the disc on, the streaks and the clump: the window's size changed every 4 frames from its size at the start down to the "
            "smallest window and back, as a corner is dragged. Each size makes the swapchain and the pictures again. The window is put back after.");
        // 0.95.0: the spinning hole's disc at its thickness (blackhole/kerr_closed.h THE DISC'S SURFACE), from the closest place the camera rule allows near the plane
        add(true, "blackhole.thick_spin", BenchKind::BlackHoleThickSpin, -1, "Black Hole Lab, the top spin's thick disc from the closest place at its surface",
            "A feeding hole at spin 0.99 (the top), the disc on at its calculated thickness, Real, the camera at 2.2 GM/cÂ² (the closest) just above the disc's "
            "surface with a 360Â° view (the widest): dragged round 2 rad a second and down onto the surface and up again for 0.6 s, then let go to glide 0.6 s.");
        // 0.86.0: the stars on the camera's exposure (orbit/star_light.h); in the Hard list in place of blackhole.film_soft (its drawing removed, PLAN_REVIEW.md R6)
        add(true, "orbit.true_light_stars", BenchKind::OrbitTrueLightStars, -1, "Orbit Lab, True sunlight with the stars on Neptune's exposure, turning",
            "Lighting True sunlight, Stars Full, 3D, true scale, Neptune followed from the closest zoom (1.5 of its radii): the exposure set for Neptune shows the "
            "most stars (about 2,900 of the catalogue's; their number does not depend on the zoom), each by its true light. The camera turns 0.5 rad a second as a user drags.");
        // 0.92.0: the Data panel's transfer planner (orbit/lambert.h, render/porkchop_card.h): the porkchop grid solved on the card and drawn by the panel
        add(true, "orbit.porkchop", BenchKind::OrbitPorkchop, -1, "Orbit Lab, the Data panel's porkchop plot, Earth to Mars, the dates dragged",
            "The Data panel open on the transfer planner over the Orbit Lab's default view (the Solar System today, 0.100.3), Earth to Mars, the largest grid the controls reach (256 x 256 = 65,536 cells, each one Lambert's problem): the "
            "departure window slides back and forth as a drag moves it, so a new grid is solved every frame (on the card once its start-up check has passed) and drawn.");
        // 0.94.0: the Sun's surface (render/sun_surface.h): the granulation in every pixel at the closest zoom (54 cells a pixel on the graphics card), the record's spots filled
        add(true, "orbit.sun_surface", BenchKind::OrbitSunSurface, -1, "Orbit Lab, the Sun's surface at the closest zoom, turning, time running",
            "The Sun in 3D at true scale from the closest the camera may come (1.5 radii), 10 May 2024 (7 groups filled, region 3664 the darkest), the "
            "granulation in every pixel (NASA's photo held off), time at 1 minute a second, the camera turning 0.5 rad a second as a drag does.");
        // 0.101.0: Equations paper visual skin with spinning black hole and monochrome black-ink moving gas disc
        add(true, "blackhole.equations", BenchKind::BlackHoleEquations, -1, "Black Hole Lab, Equations paper skin with spinning hole and black-ink disc",
            "A feeding hole spinning at 0.9 with Equations paper on (clean paper; the disc engraved in rings of the lab's real equations that turn with the "
            "gas; white horizon equations turning in the shadow), gas disc on (moving streaks and clump at the fastest rate), from 10 GM/c\xC2\xB2 with a 60\xC2\xB0 view, "
            "turning slowly round the axis.");
        // 0.104.0: the Collider Lab's detector and tracks (Renderer2D on the GPU): tau pairs at 10 GeV, the most tracks of the lab's processes, many of them
        // curling at the top field; the 3D view with every layer, turned as a drag does, the field dragged and a new event often (the tracking redone each time)
        add(true, "collider.orbit", BenchKind::ColliderOrbit, -1, "Collider Lab, tau pairs at 10 GeV, the detector turning, the field dragged",
            "e+e- -> tau+ tau- at 10 GeV, 3D view (perspective, lit cut-away walls, tracker staves, 3D calorimeter towers, depth-sorted), every layer, "
            "zoom 1, turning 0.5 rad/s and tilting, the field dragged 0.5-4 T (event curved again each step), Collide every 0.4 s shown whole (no flight), "
            "the card's Cherenkov ring diagram in a new radiator each Collide.");
        // 0.109.0: the gas against the spin and the special radii (their five curves found on a worker for each view) at the hardest view the controls reach
        add(true, "blackhole.retro_radii", BenchKind::BlackHoleRetroRadii, -1, "Black Hole Lab, the disc against the top spin with the special radii, circled",
            "A feeding hole at the top spin (0.99), the gas disc going round against the spin (retrograde), Show special radii on, the moving gas at the fastest "
            "rate, at the closest distance with the widest view; dragged round as blackhole.circle_spin (each new view finds the radii's curves again).");
        // 0.118.0: the detector's material (collider/detector.h, DetectorModel::Realistic): Z0 -> q qbar, the most tracks, shower slices and conversions of the
        // lab's processes, each slice a 3D box; the 3D view with every layer at the top field, turned as a drag does, a new event often (stepped again each time)
        add(true, "collider.material", BenchKind::ColliderMaterial, -1, "Collider Lab, Z0 to quark jets in the detector's material, turning",
            "e+e- -> q qbar at 91.19 GeV, the real detector (material: energy loss, scattering, conversions, showers in slices), 3D view, every layer, "
            "zoom 1, the top field, turning 0.5 rad/s and tilting, Collide every 0.4 s shown whole (no flight).");
        // ---- All scenes: the scenes that run with room to spare (0.83.0: moved from the Hard list, ids and set-ups the same), then the easy ones and the old processor twins ----
        // 0.91.0: moved here from the Hard list by the owner's rule (DECISIONS.md, 24 Nov 2026: 1 % low 684.4 fps in bench_0.85.2, at least 1.5 x 255 Hz) to make room for atom.slice_dense
        // 0.92.0: moved here from the Hard list by the owner's rule (DECISIONS.md, 24 Nov 2026) to make room for orbit.porkchop and its wait: 1 % low 524.3 and 406.2 fps in bench_0.85.2, over 1.5 x 255 Hz
        // 0.93.0: moved here from the Hard list by the owner's rule (DECISIONS.md, 24 Nov 2026) to make room for atom.stark_drag: 1 % low 435.8 fps in bench_0.85.2, over 1.5 x 255 Hz
        // 0.94.0: moved here from the Hard list by the owner's rule (DECISIONS.md, 24 Nov 2026) to make room for orbit.sun_surface and its waits: 1 % low 650.9 fps in bench_0.85.2, over 1.5 x 255 Hz
        // 0.95.0: moved here from the Hard list to make room for blackhole.thick_spin within the owner's 4.9 minutes: the same hole, distance and view (circled
        // and dragged through the plane, so its camera stops at the disc's surface too)
        // 0.84.0: the held camera's own shift drawn ray by ray (blackhole.extreme reaches the same view but drags the spin for 40 % of its time and turns by setting the angles)
        // 0.96.0: moved here from the Hard list by the owner's rule (DECISIONS.md, 24 Nov 2026) to make room for orbit.jupiter_limb: 1 % low 639.3 fps in bench_0.85.2, over 1.5 x 255 Hz
        // 0.100.3: moved here from the Hard list by the owner's job of 1 Dec 2026 (the RX 9060 XT speed sweep): orbit.real_fast, orbit.heaviest, atom.all_enlarged,
        // orbit.true_light, atom.slice_dirac_drag, molecule.vib_density, atom.slice_dense, atom.jump_all and orbit.jupiter_limb (ids and set-ups the same)
        add(false, "orbit.real_fast", BenchKind::OrbitRealFast, -1, "Orbit Lab, Real planet physics with relativity at the fastest time",
            "Planet physics Real (the n-body integration, general relativity 1PN on), moons on, 3D, every extra, zoom x1, the fastest time (1 s = about 50 years): "
            "the integrator walks about 50 years a second and makes its stretches ahead on a thread of its own.");
        add(false, "orbit.heaviest", BenchKind::OrbitHeaviest, -1, "Orbit Lab, the heaviest view",
            "3D, belts and Oort cloud (6,000 rocks), every extra, the full night sky with constellation lines and names, far-away things, full orbit trails, true scale, "
            "the fastest time (1 s = about 50 years), zoom x1, Simple planet physics. The rocks' places come from the graphics card where it can (Vulkan).");
        add(false, "atom.all_enlarged", BenchKind::Atom, atom::kBenchAllEnlarged, "Atom Lab, every electron, Shells enlarged, Glow, Ultra, the camera turning",
            "The heaviest atom with every electron (oganesson-294, 118 electrons; its decay clock held), Cloud 3D, Whole atom, Radius Shells enlarged, Glow, Cloud density "
            "Ultra (240,000 dots: 48,000 per electron, at most 240,000), zoom 0.5 (log10; the cloud fills the picture), the camera turning 0.8 rad a second.");
        // 0.85.0 (the outside review, PLAN_REVIEW.md R1-R4; the limit raised once to 4.9 minutes by the owner, 25 Nov 2026)
        add(false, "orbit.true_light", BenchKind::OrbitTrueLight, -1, "Orbit Lab, True sunlight: Neptune followed, then Earth, in turn",
            "Lighting True sunlight (each body by its distance from the Sun, the exposure set for the followed one, its readout), 3D, true scale, moons on: Neptune followed "
            "close up (zoom 3.9) and Earth (zoom 4.5) in turn every 1.6 s, the camera turning 0.5 rad a second. Each switch sets a new exposure for every ball and ring.");
        add(false, "atom.slice_dirac_drag", BenchKind::Atom, atom::kBenchSliceDirac, "Atom Lab, the Slice of a Dirac state, the cut dragged",
            "uranium-238 (one electron), 4f, Relativity Dirac, Slice view, Classic, Ultra (48,000 dots), zoom 0: the cut moves 0.01 every frame as atom.slice_drag.");
        add(false, "molecule.vib_density", BenchKind::MoleculeVibDensity, -1, "Molecule Lab, the vibrating density playing",
            "water (the only molecule with a vibrating density file, H2O_vib.pld, 1.7 MB), Density style, its first mode playing, 100,000 dots, cloud and surface, "
            "zoom x1.6: the density is blended and its surface made again for every new phase of the swing.");
        add(false, "atom.slice_dense", BenchKind::Atom, atom::kBenchSliceDense, "Atom Lab, the Slice's outer electron alone, the cut dragged",
            "0.91.0: sodium-23, every electron, its outer electron put in 3d, Slice view, Outer electron's dots: Outer electron alone (every dot the outer electron's), Glow, "
            "Ultra (the most dots), zoom 0: the cut moves 0.01 every frame from -0.90 to +0.90 and back, as atom.slice_drag.");
        add(false, "atom.jump_all", BenchKind::Atom, atom::kBenchJumpAll, "Atom Lab, a jump with every electron held in flight",
            "The heaviest atom with level clouds (radium-226), Cloud 3D, every electron, Shells enlarged, Glow, Ultra: a jump between two measured levels held half way "
            "(the two levels' clouds cross-faded every frame), zoom 0 (the cloud fills the picture), the camera turning 0.8 rad a second.");
        // 0.96.0 (outside review of 28 Nov 2026, part C): Jupiter's own edge and phase law in every pixel of its ball (kPlanetFS uGiant, render/giant_photometry.h)
        add(false, "orbit.jupiter_limb", BenchKind::OrbitJupiterLimb, -1, "Orbit Lab, Jupiter filling the view with its own edge and phase law, turning",
            "Jupiter followed in 3D at true scale from the closest the camera may come (1.5 radii: the ball fills the picture, every pixel through the law), True "
            "sunlight, time stopped: the camera turns 0.5 rad a second and tilts, so the phase angle and the law's factors change every frame.");
        add(false, "blackhole.over_poles", BenchKind::BlackHoleOverPoles, -1, "Black Hole Lab, dragged over both poles at the top spin",
            "A feeding hole at spin 0.99 (the control's top), the disc on, Real, the starting view: dragged up and down from the pitch limit near one pole to the "
            "other and back (0.01 to pi - 0.01 rad from the axis) at 1.2 rad a second, through the disc's plane.");
        add(false, "blackhole.close_spin", BenchKind::BlackHoleCloseSpin, -1, "Black Hole Lab, circling at the closest distance and the top spin",
            "A feeding hole at spin 0.99 (the top), the disc on, Real, the camera at 2.2 GM/c\xC2\xB2 (the closest) with a 360\xC2\xB0 view (the widest): dragged round 2 rad "
            "a second and up or down for 0.6 s, then let go to glide 0.6 s, over and over. Each ray's colour and light carry the camera's own shift.");
        add(false, "blackhole.moving_gas", BenchKind::BlackHoleMovingGas, -1, "Black Hole Lab, the moving gas at the fastest rate while the view turns",
            "A feeding hole spinning at 0.9, Real look, the moving gas on (the clump and the patches, the light's travel time per pixel) at the fastest rate (10^7), "
            "from 10 GM/c\xC2\xB2 with a 60\xC2\xB0 view, 10\xC2\xB0 above the disc (the hardest of five views tried, 2.2 to 20 GM/c\xC2\xB2): the camera turns slowly "
            "round the axis. A new picture every frame; the sky and disc per pixel on the graphics card where its check passed.");
        add(false, "blackhole.edge_on", BenchKind::BlackHoleEdgeOn, -1, "Black Hole Lab, Sagittarius A*'s disc seen edge on, turning",
            "Sagittarius A*, the disc on, feeding 0.11, from 57.5 GM/c\xC2\xB2 in the disc's plane (pitch 1.575 rad, the view of the 0.82.1 bug; since 0.94.1 the camera stops just under the disc's surface), the streaks and the "
            "clump on, Real: the camera turning slowly round the axis (0.15 rad a second).");
        add(false, "orbit.sun_edge", BenchKind::OrbitSunEdge, -1, "Orbit Lab, the Sun close up (measured edge, the day's sunspots), then an eclipse",
            "The Sun followed, filling the view (zoom 2.6), on 10 May 2024 00:00 UT (7 recorded sunspot groups, filled since 0.94.0), its edge by Neckel & Labs 1994, "
            "turning; after half the time Earth at the app's eclipse date (12 Aug 2026 17:46 UT), the Moon's shadow on it with the measured edge, turning.");
        add(false, "orbit.oort_region", BenchKind::OrbitOortRegion, -1, "Orbit Lab, zoomed out to the Oort cloud's model dots",
            "The heaviest view's settings (belts and the Oort cloud's 3,000 model dots, every extra, the full sky) zoomed out to show 100,000 AU (zoom -4.4), "
            "Sedna, 2012 VP113 and 2015 TG387 marked, the camera turning 0.5 rad a second.");
        add(false, "molecule.live_hot", BenchKind::MoleculeLiveHot, -1, "Molecule Lab, the largest molecule live at 1,500 K, the camera turning",
            "benzene (12 atoms, the most of the molecules with vibrations), Live at 1,500 K (every mode at once), Space-filling (Density does not offer Live; "
            "the heavier of Ball and stick and Space-filling, REPORT 0.83.0), zoom x4, the camera turning 0.8 rad a second.");
        add(false, "orbit.saturn", BenchKind::OrbitSaturn, -1, "Orbit Lab, Saturn close up, the camera turning",
            "Saturn followed, true scale, 3D, zoom 4.1 (log10, the control goes to 5.5; the rings and part of the planet fill the picture), the camera turning 0.5 rad a "
            "second and tilting, time stopped. The rings from Cassini's profile, per pixel on the graphics card (Vulkan) once its check passed; the planet's map and its shadow on the rings.");
        add(false, "orbit.earth", BenchKind::OrbitEarth, -1, "Orbit Lab, Earth close up with its air and the Moon's shadow, the camera turning",
            "12 Aug 2026 17:46 UTC: the app's own Moon (ELP2000-82B) puts its shadow axis 0.90 Earth radii from Earth's centre (found with the app's geometry, app_tests "
            "checks it). Earth followed, true scale, 3D, the closest zoom (5.5 asked; 0.75.0: the camera stays 1.5 Earth radii from its middle, zoom 5.14), the camera aimed at the shadow over Greenland and turning to and fro, time stopped.");
        add(false, "orbit.sky", BenchKind::OrbitSky, -1, "Orbit Lab, the full night sky with constellations, the camera turning",
            "3D, Stars Full (the Gaia map and 2,874 catalogue stars), constellation lines and names, the extras off so the sky is the picture (it fills the picture "
            "at every zoom; zoom 0, x1), the camera turning 0.5 rad a second and tilting, time stopped.");
        add(false, "orbit.journey", BenchKind::OrbitJourney, -1, "Orbit Lab, the Journey tour through all its scales",
            "The Journey (Earth, the Moon, Earth's path, the planets, Voyager 1, the Oort cloud, Alpha Centauri, the Pleiades, the galactic centre: zoom 4.6 down to -9) "
            "run faster so the whole trip fits the counted time; every zoom from the start to the end is drawn.");
        add(false, "atom.slice_drag", BenchKind::Atom, 14, "Atom Lab, the Slice view with the cut dragged",
            "uranium-238, Slice view, 4f, Classic, 12,000 dots, 90 % outline On: the cut moves 0.01 every frame from -0.90 to +0.90 and back, so the cut's dots and the "
            "outline's contour are made again every frame (the contour on the graphics card where it can (Vulkan): new pictures are the contours that came back).");
        add(false, "atom.slice_super_drag", BenchKind::Atom, atom::kBenchSliceSuper, "Atom Lab, the Slice of a superposition with the cut dragged",
            "mendelevium-258 (one electron), Slice view, the superposition 2p + 5f (50 %), Relativity (Dirac levels) On, phase colours Wheel, Classic, Ultra: the cut moves "
            "0.01 every frame from -0.90 to +0.90 and back, as atom.slice_drag. The Slice's card program makes both states' attempts; the processor picks "
            "the state from the same random number.");
        add(false, "atom.slice_all_drag", BenchKind::Atom, atom::kBenchSliceAll, "Atom Lab, the Slice with every electron, the cut dragged",
            "oganesson-294, every electron, Whole atom, Slice view, Classic, Ultra (240,000 dots), zoom -0.5: the cut moves 0.01 every frame as atom.slice_drag.");
        add(false, "atom.side_all_classic", BenchKind::Atom, atom::kBenchSideAllClassic, "Atom Lab, the side view with every electron, Classic",
            "oganesson-294, every electron, Whole atom, Shells enlarged, Cloud (the side view), Classic, Ultra (240,000 dots), zoom -0.5, zoomed in to +0.5 and back as a wheel does.");
        add(false, "atom.slice_glow_ultra", BenchKind::Atom, atom::kBenchSliceGlowUltra, "Atom Lab, the Slice of one state at Ultra, Glow, the cut dragged",
            "uranium-238, 4f, Slice view, Glow, Ultra (48,000 dots), zoom -0.5: the cut moves 0.01 every frame as atom.slice_drag.");
        add(false, "atom.slice_classic_ultra", BenchKind::Atom, atom::kBenchSliceClassicUltra, "Atom Lab, the Slice of one state at Ultra, Classic, the cut dragged",
            "uranium-238, 4f, Slice view, Classic, Ultra (48,000 dots), zoom -0.5: the cut moves 0.01 every frame as atom.slice_drag.");
        add(false, "atom.all_true_zoomed", BenchKind::Atom, atom::kBenchAllTrueZoomed, "Atom Lab, every electron at True scale, zoomed in on the inner shells",
            "oganesson-294, Cloud 3D, Whole atom, True scale, Glow, Ultra (240,000 dots), zoom 2.5 (log10): the inner shells fill the picture and most dots lie "
            "beyond it, the camera turning 0.8 rad a second.");
        add(false, "atom.all_one_orbital", BenchKind::Atom, atom::kBenchAllOneOrbital, "Atom Lab, every electron, One orbital, the camera turning",
            "oganesson-294, Cloud 3D, Electrons All, Show One orbital (5f: every orbital keeps the same 48,000 dots at Ultra and the view fits it, so the one with the "
            "most lobes is taken), Glow, Ultra, zoom 0.3, the camera turning 0.8 rad a second.");
        add(false, "atom.all_classic", BenchKind::Atom, atom::kBenchAllClassic, "Atom Lab, every electron, Classic dots with phase colours Wheel",
            "oganesson-294, Cloud 3D, Whole atom, Shells enlarged, Classic dots, Ultra (240,000 dots), zoom 0.5, turning 0.8 rad a second. Phase colours Wheel is set, "
            "but the whole atom's colours are its shells (the Phase choice applies to one orbital): no phase picture exists for every electron.");
        add(false, "atom.nucleus_density", BenchKind::Atom, atom::kBenchNucleusDensity, "Atom Lab, the biggest nucleus in the Density look, still and then turning",
            "oganesson-294, Orbit view, the nucleus's Density look, zoomed until a nucleon is 36 points across, just inside the Density look in any window size (0.68.1; 0.56.1-0.68.0 used a fixed zoom that left the look in a big window): the first half of the counted time "
            "standing still (is its density grid made again while nothing changes?), the second half turning 0.8 rad a second.");
        add(false, "molecule.density", BenchKind::MoleculeDensity, -1, "Molecule Lab, the Density style of the biggest molecule, the camera turning",
            "benzene (12 atoms, the most of the molecules with a density file), Density style, 100,000 dots (the most), cloud and surface both shown, the surface coloured "
            "by the potential, zoom x1.6 (the surface fills the picture), the camera turning 0.8 rad a second: the surface's triangles are sorted again as it turns.");
        add(false, "molecule.spacefill_vib", BenchKind::MoleculeSpaceVib, -1, "Molecule Lab, Space-filling with a vibration, the camera turning",
            "benzene (12 atoms, the most of the lab's molecules), Space-filling, zoom x4 (its atoms fill the picture), its first vibration playing (3 times bigger), the "
            "camera turning 0.8 rad a second.");
        add(false, "blackhole.disc_streaks", BenchKind::BlackHoleDiscStreaks, -1, "Black Hole Lab, the disc's surface and streaks at the closest distance, turning",
            "The feeding preset (spin 0), Real look: the disc at its true thickness with its streaks and the clump moving at the fastest rate (10^7), the camera at "
            "2.2 GM/c\xC2\xB2 (the closest the control allows) with a 360\xC2\xB0 view (the widest), 10\xC2\xB0 below the disc, turning slowly round the axis. "
            "A new picture every frame on the graphics card.");
        add(false, "ui.guide_scroll", BenchKind::UiGuideScroll, -1, "Pages, the longest Learn guide scrolled",
            "The longest Learn guide (the Orbit Lab's timeline: 7,157 px of scrolling at 1280 x 800) open in the reading view over its lab, scrolled from top to bottom "
            "at a steady rate in the counted time (and back up in the warm-up).");
        add(false, "ui.data_plot", BenchKind::UiDataPlot, -1, "Panels, the Data panel's largest table plotted with a fit",
            "The Data panel open with the largest table the labs offer (the Atom Lab's binding energy per nucleon, 2,549 measured nuclides) plotted with a fit (its first "
            "worked analysis with one, else a straight line) and its band, over the Atom Lab turning 0.8 rad a second.");
        add(false, "orbit.alphacen", BenchKind::OrbitAlphaCen, -1, "Orbit Lab, Alpha Centauri from the whole system to Proxima's planets, turning",
            "System Alpha Centauri, 3D, Stars Full with constellation lines and names, orbit paths, Proxima followed, the fastest time: zoom -3.6 (the whole system) "
            "through Proxima's planets to 4.0 (Proxima fills the picture) and back every 8 s, the camera turning 0.5 rad a second and tilting. The orbits are the card's lines where its check passed.");
        add(false, "orbit.flyby", BenchKind::OrbitFlyby, -1, "Orbit Lab, a fly-by of Saturn from the closest zoom, through the ring plane",
            "Saturn followed, true scale, 3D, the closest zoom (the camera 1.5 Saturn radii from its middle, zoom 4.17), every extra on, Stars Full with constellations, "
            "time stopped; the camera turning 0.5 rad a second and tilting 1 to 53 degrees above the ecliptic, through the ring plane: rings, lines and moons pass "
            "close to it and behind it (cut at the near plane, on the card).");
        add(false, "orbit.earth_clouds", BenchKind::OrbitEarthClouds, -1, "Orbit Lab, Earth close up with its clouds, the camera turning round it",
            "0.77.0: Earth followed, true scale, 3D, the closest zoom (5.5 asked, 5.14 drawn), its map, clouds (one map, the planet shader reads them from the map's alpha) "
            "and air on the graphics card, the camera turning 0.5 rad a second all round it and tilting, time stopped.");
        add(false, "orbit.comet_tails", BenchKind::OrbitCometTails, -1, "Orbit Lab, comet Hale-Bopp's calculated tails, the camera turning",
            "0.78.0: Hale-Bopp followed at its perihelion (29 Mar 1997 on the lab's orbit), 3D, the closest zoom that shows its whole dust tail (the farthest grain at "
            "0.3 of the picture's smaller side from the head), every comet on: 6,400 dust grains a comet on their Kepler orbits (the graphics card), the gas tail, "
            "the camera turning 0.5 rad a second and tilting, time running at 1 day a second.");
        add(false, "orbit.rocks8", BenchKind::OrbitRocks8, -1, "Orbit Lab, 8 times the rocks",
            "orbit.heaviest with 8 times the rocks in the belts and the Oort cloud (48,000, the same kinds of orbits, a fixed seed); the rocks do not pull on each other.");
        add(false, "atom.nucleus_whole", BenchKind::Atom, 15, "Atom Lab, the whole nucleus of oganesson-294",
            "oganesson-294, Orbit view, the whole nucleus in view, Accurate quarks, + Sea, Nucleons; nothing moves.");
        add(false, "atom.phase_wheel", BenchKind::Atom, 5, "Atom Lab, phase colours Wheel, Cloud 3D, 48,000 dots",
            "uranium-238, Cloud 3D, 4f, Classic, Ultra, Phase colours Wheel; nothing moves.");
        add(false, "atom.jump_held", BenchKind::Atom, 8, "Atom Lab, a one-electron jump held half way",
            "uranium-238 (one electron), Cloud 3D, 4f, Classic, Ultra: an emitted jump held half way.");
        add(false, "atom.superposition", BenchKind::Atom, 12, "Atom Lab, the superposition 2p z + 3d z2 (beats)",
            "uranium-238 (one electron), Cloud 3D, Classic, Ultra, 2p z with 3d z2, 50 % each: the dots' colours change every frame.");
        add(false, "atom.outline_first", BenchKind::Atom, 13, "Atom Lab, the first use of an outline",
            "uranium-238, Cloud 3D, 4f, Normal: the 90 % outline switched on with its cache emptied every 120 frames.");
        add(false, "atom.chart_chain", BenchKind::Atom, 19, "Atom Lab, the chart of nuclides tilted, with the decay chain",
            "The chart as a landscape at full tilt, 3,557 blocks, uranium-238's decay chain walked five steps; nothing moves.");
        add(false, "atom.uranium_true", BenchKind::Atom, atom::kBenchGlowAllScene, "Atom Lab, uranium's whole atom at True scale (auto-fit)",
            "uranium-238, every electron, Whole atom, True scale, Glow, Ultra (240,000 dots), auto-fit: the cloud is a dot of a few pixels (moved here in 0.56.1).");
        add(false, "atom.phase_wheel_cpu", BenchKind::Atom, 20, "Atom Lab, phase colours Wheel, GPU colours OFF", "atom.phase_wheel with the processor colouring every dot.", "atom.phase_wheel");
        add(false, "atom.jump_held_cpu", BenchKind::Atom, 22, "Atom Lab, a jump held half way, GPU superposition OFF", "atom.jump_held with the processor working out the colour groups.", "atom.jump_held");
        add(false, "atom.superposition_cpu", BenchKind::Atom, 25, "Atom Lab, the superposition, GPU superposition OFF", "atom.superposition with the processor working out the colour groups.", "atom.superposition");
        add(false, "atom.outline_first_cpu", BenchKind::Atom, 26, "Atom Lab, the first outline, GPU outline OFF", "atom.outline_first with the processor making the outline's 64\xC2\xB3 grid.", "atom.outline_first");
        add(false, "atom.slice_drag_cpu", BenchKind::Atom, 27, "Atom Lab, the Slice view dragged, GPU outline OFF", "atom.slice_drag with the processor making the cut's contour values.", "atom.slice_drag");
        add(false, "orbit.heaviest_cpu", BenchKind::OrbitHeaviestCpuRocks, -1, "Orbit Lab, the heaviest view, GPU rocks OFF", "orbit.heaviest with the processor placing the 6,000 rocks.", "orbit.heaviest");
        add(false, "orbit.rocks8_cpu", BenchKind::OrbitRocks8CpuRocks, -1, "Orbit Lab, 8 times the rocks, GPU rocks OFF", "orbit.rocks8 with the processor placing the 48,000 rocks.", "orbit.rocks8");
        add(false, "atom.uranium_true_cpu", BenchKind::Atom, atom::kBenchGlowAllCpuScene, "Atom Lab, uranium's whole atom, GPU cloud OFF", "atom.uranium_true with the processor turning, sorting and sending every dot.", "atom.uranium_true");
        return v;
    }();
    return v;
}

int benchSceneIndex(const std::string& id) {
    const std::vector<BenchSceneText>& v = benchSceneTexts();
    for (std::size_t i = 0; i < v.size(); i++) if (v[i].id == id) return int(i);
    return -1;
}

double benchPlannedS() {
    return kBenchHardScenes * (kBenchWarmupS + kBenchMeasureS) + kBenchResponseActions * kBenchResponsePlanS + kBenchIdleEntries * kBenchIdlePlanS;
}

// the default run takes about four minutes (the owner's decision in 0.56.1's job): 24 scenes of 6.5 s, 33 waits of about 1.6 s, 6 labs left alone about 4 s.
// 0.64.0: 32 scenes (the six heavy views the benchmark missed, CLAUDE.md: a heavy view goes to the Hard list), so about four and three-quarter minutes (REPORT 0.64.0)
// 0.72.0: 33 scenes (blackhole.moving_gas, CLAUDE.md: a new drawing adds its scene): 291.3 s planned, over 0.64.0's 4.85 minutes by 0.3 s; the limit is 4.9
// minutes now (nothing shortened, REPORT 0.72.0)
// 0.73.0: 34 scenes (orbit.alphacen, CLAUDE.md: a new drawing adds its scene): 297.8 s planned; the limit is 5.0 minutes now (nothing shortened, REPORT 0.73.0)
// 0.75.0: 35 scenes (orbit.flyby, CLAUDE.md: a new drawing adds its scene): 304.3 s planned; the limit is 5.1 minutes now (nothing shortened, REPORT 0.75.0)
// 0.77.0: 36 scenes (orbit.earth_clouds, CLAUDE.md: a new drawing adds its scene): 310.8 s planned; the limit is 5.2 minutes now (nothing shortened, REPORT 0.77.0)
// 0.78.0: 37 scenes (orbit.comet_tails, CLAUDE.md: a new drawing adds its scene): 317.3 s planned; the limit is 5.3 minutes now (nothing shortened, REPORT 0.78.0)
// 0.79.0: 38 scenes (blackhole.disc_streaks, CLAUDE.md: a new drawing adds its scene) and 36 waits (response.blackhole_streaks: a new wait adds its line):
// 328.6 s planned; the limit is 5.5 minutes now (nothing shortened, REPORT 0.79.0)
// 0.81.0: 39 scenes (blackhole.film_soft, CLAUDE.md: a new drawing adds its scene; no new wait): 335.1 s planned; the limit is 5.6 minutes now (nothing
// shortened, REPORT 0.81.0)
// 0.82.0: 40 scenes (blackhole.circle_spin, CLAUDE.md: a new drawing adds its scene) and 39 waits (response.blackhole_tilt: a feature with a wait adds its
// line): 346.4 s planned; the limit is 5.8 minutes now (nothing shortened, REPORT 0.82.0)
// 0.83.0: the Hard list cleaned by the owner's rule of 24 Nov 2026 (1 % low at least 1.5 x the refresh rate moves a scene to All scenes): 26 scenes (17 kept,
// 9 new) and 42 waits (response.blackhole_dolly): 260.2 s planned. The limit is fixed at 4.5 minutes (kBenchLimitS) and is not raised again.
// 0.85.0: 30 scenes (orbit.true_light, orbit.sun_edge, orbit.oort_region) and 45 waits (response.sunspot_table): 291.0 s planned. The owner raised the limit
// once to 4.9 minutes for them (25 Nov 2026, DECISIONS.md).
// 0.86.0: 30 scenes: orbit.true_light_stars in place of blackhole.film_soft (removed with Film's see-through disc, R6), the same 291.0 s.
// 0.87.0: 46 waits (response.blackhole_return, done once): 292.6 s planned, under the 4.9 minutes. No new scene: the real light adds no pass.
// 0.92.0: 29 scenes (orbit.porkchop in; orbit.sun_edge and orbit.oort_region to All scenes by the 1.5 x refresh rule) and 47 waits (response.porkchop_grid): 287.7 s planned, under the limit.
// 0.93.0: 29 scenes (atom.stark_drag in; blackhole.edge_on to All scenes by the 1.5 x refresh rule).
// 0.94.0: 29 scenes (orbit.sun_surface in; blackhole.moving_gas to All scenes by the 1.5 x refresh rule) and 49 waits (response.sun_photo.network and .cache, each once): 290.9 s planned.
// 0.100.2: 28 scenes (blackhole.film_tilt removed with the Film look, the owner's decision of 30 Nov 2026) and 43 waits (response.blackhole_look and _look_back, 3 tries each): 274.8 s planned.
// 0.100.3: 19 scenes (nine to All scenes by the owner's job of 1 Dec 2026) and the same 43 waits: 216.3 s planned.
// 0.109.0: 22 scenes (blackhole.retro_radii) and 48 waits (response.blackhole_radii, 3 tries): 243.8 s planned.
static_assert(kBenchHardScenes * (kBenchWarmupS + kBenchMeasureS) + kBenchResponseActions * kBenchResponsePlanS + kBenchIdleEntries * kBenchIdlePlanS <= kBenchLimitS,
              "the default benchmark run is planned at about four minutes");
static_assert(kBenchHardScenes * (kBenchWarmupS + kBenchMeasureS) + kBenchResponseActions * kBenchResponsePlanS + kBenchIdleEntries * kBenchIdlePlanS >= 3.5 * 60,
              "the default benchmark run is planned at about four minutes");

}  // namespace app
