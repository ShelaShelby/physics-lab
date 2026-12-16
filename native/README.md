# Physics Lab — Windows app

Physics Lab for Windows, in C++ (C++17, SDL3, Vulkan, Dear ImGui). Version **0.97.2 alpha**. The app draws everything with Vulkan (1.3 or 1.4, or 1.2 with VK_KHR_dynamic_rendering and VK_KHR_synchronization2); a PC whose Vulkan cannot start gets a message naming what is needed. Five labs:
- **Orbit Lab**: the real Solar System from JPL Horizons (Simple or Real physics, relativity, the Moon from ELP2000-82B, eclipse shadows, Earth's air, true sunlight at each body's distance (a camera's exposure, the stars on it too), the Sun's measured edge (Neckel & Labs 1994), its recorded sunspot groups since 1874 with their measured darkness, granulation, and NASA SDO's photo of the surface for the shown day (from December 2010, downloaded on Windows), the Oort cloud sampled from a published model, Saturn's rings from Cassini, each part at its own viewing angle, drawn per pixel by the graphics card on Vulkan with the processor's triangles as reference; the 3D view a pinhole camera with a 45-degree field that flies closer as you zoom, the sky through the same lens); and, with its System switch, the Alpha Centauri system (A and B on their measured orbit, Proxima and its planets b and d, the disputed Proxima c and an unconfirmed candidate dashed, the sky seen from there with our Sun; the planets' tilt assumed, their sizes unknown).
- **Atom Lab**: any nucleus, down to quarks; one electron (exact, with Dirac's relativity) or every electron of the neutral atoms (Dirac-Hartree-Fock orbitals computed for the app);
  photon jumps along NIST's measured lines: one electron for every element, every electron shown for 16 atoms (Li, Na, K, Rb, Cs, Fr, He, Be, Mg, Ca, Zn, Sr, Cd, Ba, Hg, Ra;
  GRASP2018 clouds per level). The other atoms say why they have no jumps. Atoms in a magnetic field: the Zeeman effect from weak to strong field (Paschen-Back), the split lines
  with their polarisations, Landé g against NIST's measured g. The chart of nuclides (NUBASE2020, AME2020) with decay chains.
- **Molecule Lab**: 15 small molecules in their measured shape, a calculated electron density, vibrations and an infrared spectrum, the diatomics' anharmonic bond that breaks (Morse curve against measured levels and dissociation energies), and the straight molecules' rotation (levels, populations, HCl's rotation-vibration lines).
- **Black Hole Lab**: a black hole, spinning up to 0.99 of the largest spin or not at all, in front of our own sky (Gaia's map and the catalogue stars), as a camera held still at its distance sees it (round a spinning hole carried round by the turning space), its own shift of colour and brightness drawn ray by ray: the exact shadow, the bent sky, every star's images; Sagittarius A* and M87* with their measured mass and distance (spin not measured: they start at 0); a model thin gas disc (Page & Thorne) orbiting with the spin (round the spinning hole the graphics card works out every pixel's light path from the closed formulas, the processor's table as reference and fallback), in true colour, through a camera's response curve (Reinhard et al. 2002) at a stated exposure; the gas moving at its true speeds with the light's travel time per pixel, a bright clump and patches (labelled models), clocks far away and on the clump, a pause and a rate; with a third preset "A feeding black hole (model)"; one look, the standard disc model (0.100.2: the Film look was removed); the stars at their true brightness beside the disc (black) and the glare an average eye would see (the CIE's glare equation). A calculated model.
- **Collider Lab**: electron-positron collisions from 1 to 250 GeV at the lowest order of the Standard Model (PDG 2025 masses, widths, lifetimes and branching fractions; cross sections from the PDG's Review 51), the J/ψ, Υ(1S), Z and φ resonances, the particles' decays with their measured lifetimes, and an ideal detector or a detector with material in XY, signed RZ and perspective 3D with curved tracks in a chosen field, 3D calorimeter towers, the missing momentum, and each collision played slowed down at the particles' true speeds. A calculated model.
  - Split shares the event, clock and selection. XY looks along the beam. Side uses ROOT’s [TEveRhoZProjection](https://github.com/root-project/root/blob/master/graf3d/eve/src/TEveProjections.cxx) convention. Horizontal z follows the beam. Vertical radius is negative for y below zero. Paths break at that seam. Azimuth cannot be recovered.
  - Click XY, RZ or 3D to maximize a pane. Split returns to all three when space allows. Drag to pan in XY or RZ. Drag to rotate in 3D and use right or middle drag to pan. Wheel to zoom at the pointer. Click a track or deposit for its measurements and double-click to focus. Reset fits one pane. R or Home fits all three.
  - In Discovery, the energy window and process are independent. The W-pair window spans a threshold at twice the W mass. Finite decay widths allow lighter pairs below it. The largest observed count is a sample statistic.

App-wide: a units-aware calculator (CODATA 2022), the Data panel (each lab's tables with units and sources, plots, fits, CSV), search (Ctrl+K), themes, the Learn guides,
Journey (a scale tour), Save picture and a Benchmark. About lists every data source (*Where the facts come from*); 🕰 What's new has every version (`src/ui/changelog.cpp`).
The app is in **alpha**: features are still being added. The design of the interface is in `docs/DESIGN-1.0.md`.

Repositories: ShelaShelby/physics-lab (public, this app, one branch `native`), ShelaShelby/physics-lab-sources (private, the saved papers and pages) and ShelaShelby/physics-lab-archive (private, the history before 15 Nov 2026, read-only).

The repository is public. `native/data` holds the project's own outputs, small tables with their reference, raw US-government datasets (NIST, NASA/JPL) and, for each test that needs numbers from a paper or saved page, a small extract (`*.extract.txt`). The papers, scans, preprints, saved web pages and downloads of unclear terms themselves are in the private repo `ShelaShelby/physics-lab-sources` (same paths under `data/`); `native/data/SOURCES.md` lists each with its reference, URL, date and sha256, and `native/tools/check_sources.py` checks them against a checkout of that repo.

## Getting the .exe without building

The newest build is always on the GitHub **Release tagged `latest`**
(`https://github.com/ShelaShelby/physics-lab/releases/tag/latest`). Download `PhysicsLab-windows-x64.zip`, unzip it and run `PhysicsLab.exe`.
No installer and no extra DLLs are needed. The zip also holds the licences of the bundled fonts (`font-licences`) and of SDL3 and Dear ImGui (`licences`).
Each run of the **Native Windows build** workflow (Actions tab; it runs on every push to `native` that changes `native/`) also attaches the zip.

### If Windows warns you

The app is **not code-signed** (signing costs money), so Windows may warn when you open it. This is a reputation warning for an app it does not know;
it does **not** mean a virus was found. Either right-click the zip, **Properties**, tick **Unblock**, **OK**, then unzip; or, at
**"Windows protected your PC"** (SmartScreen), click **More info**, then **Run anyway**. The same help is in the text of the `latest` release.

## Building on your own Windows PC

You need **Visual Studio 2022** (Community is free) with *Desktop development with C++* (it includes CMake), and **Git** (CMake downloads SDL3 and Dear ImGui
at fixed versions the first time). In a *Developer PowerShell for VS 2022*, from the repository root:

```powershell
cmake -S native -B native/build -A x64
cmake --build native/build --config Release --parallel
ctest --test-dir native/build -C Release --output-on-failure   # the physics tests
native/build/Release/PhysicsLab.exe
```

Or open the `native` folder in Visual Studio (File → Open → Folder) and press F5.

## How it is organised

| Folder or file | What is in it |
| --- | --- |
| `src/orbit/` | The Orbit Lab: units and constants (`units.h`), Solar System data, Kepler, the simulation, belts, moons, spin, sky, rings, the Alpha Centauri system (`alphacen.*`), the picture (`orbit_view.*`) |
| `src/atom/` | The Atom Lab: elements and nuclides (`atom_core.*`), the simulation (`atom_sim.*`), NIST ASD lines (`asd.*`), Dirac (`dirac*.*`), every electron (`hf.*`), the outer electron (`alkali.*`), level jumps (`levels.*`), the magnetic field (`zeeman.*`, with the exact 3j symbols `threej.*`), nucleus size and shape (`radii.*`, `quadrupole.*`), the chart of nuclides (`chart*.*`, `decay_chain.*`), the picture (`atom_view.*`) |
| `src/molecule/` | The Molecule Lab: molecules (`molecule.*`), density (`density.*`), vibrations (`vibration.*`), rotation (`rotation.*`), the anharmonic bond (`morse.*`), the picture (`molecule_view.*`) |
| `src/analysis/` | The Data panel's tables (`lab_tables.*`), text in and out (`table.*`) and fitting (`fit.*`); no graphics |
| `src/app/` | App-wide logic without graphics: settings file (`prefs.*`), texts and About (`app_text.inc`), themes (`theme_style.*`), calculator (`calc*.*`), benchmark (`bench*.*`), the graphics card's light paths' guard and log (`gpu_guard.*`), the crash-safe helper process that makes the card programs' risky first pipelines and first small runs (`gpu_helper.*`; its Vulkan side `src/render/vk_helper.cpp`) |
| `src/render/` | The Vulkan start and frames (`vk_backend.*`, shaders in `vk/`), 2D renderer (on Vulkan: `vk_draw2d.*`, `renderer2d_vk.cpp`; the card programs on Vulkan: `vk_card.*`; the Black Hole Lab's: `vk_blackhole.*`), shaders (`shaders.h`), the spinning hole's per-pixel shader's steps (`kerr_sky.*`), compute objects, planet maps, the CIE 1931 table (`cie1931.h`) |
| `src/ui/` | The panels and pages: shell, Controls, Settings, Learn tab and facts (`app_tabs.*`), About and history (`app_pages.*`), guides, calculator and Data panels |
| `data/` | The saved sources: data files and papers, most folders with a README (where it came from, when) |
| `tools/` | The scripts that build the `.inc` tables from `data/`, the DHF and GRASP2018 pipelines, `check.sh` |
| `assets/` | Fonts and planet maps built into the .exe |
| `tests/` | Unit tests against independent references, and the picture / UI checks |

All physics is in SI units. The Orbit Lab's Time speed and zoom are in "sim units" (GM of the Sun = 100, 1 year = 2π); `units.h` converts them exactly.

## Tests

`native/tools/check.sh quick` runs the physics and logic programs (`ctest -L quick`): the Orbit Lab against JPL Horizons and Kepler's laws (`orbit_physics`, `jpl_validation`,
`moon_validation`), the Atom Lab against NIST, NUBASE2020, AME2020, the IAEA tables and textbook formulas (`atom_physics`), the Molecule Lab against CCCBDB
(`molecule_logic`, `vibration_logic`, `rotation_logic`, `density_logic`), the calculator against CODATA 2022 (`calc_logic`), the fits against NIST's StRD (`analysis_logic`), and the settings
file, themes and About page (`app_settings`). `check.sh job` (every job) adds `ui_smoke`: the app starts and each lab draws. `check.sh full` adds the 13 `ui_*` tests, which start the real app headless on Linux (SDL's offscreen driver, Mesa's software Vulkan); `native/tests/TESTS.md` lists every part and why it is kept. GitHub runs the full suite on every push to `native` (workflow **Native full tests**, separate from the Windows build).

The `PL_*` environment variables read in `src/main.cpp` are for the automatic checks only (e.g. `PL_EXIT_AFTER_FRAMES=n`, `PL_SCREENSHOT=file.bmp`, `PL_ATOM=1`, `PL_THEME=paper`).
