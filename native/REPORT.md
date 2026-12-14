# Report: native 0.128.0

## What changed
- Sun granulation (shaders.h granCell, C++ twin sun_surface.h): squared distances are compared and only F1 and F2 take a sqrt. The z and y hashes are made once per row. A cross-fade pattern whose weight is exactly 0 is skipped. The C++ twin gives 0.127.0's values bit for bit.
- Atom Lab, Cloud 3D at Quarks zoom: when no dot's centre lands on the picture (new anyDotOnPicture, the same test projectCloud makes), the cloud's groups (keepGroups, kGroupsCS), cloudGpu and the CPU projection are skipped. The answer is cached on the dots' epoch and the camera. A dot on the picture: drawn as before. PL_ATOM_OFFVIEW=draw turns the skip off (checks).
- Black Hole sky cache: made and filled only after 8 pictures in a row with the same ray key (Renderer2D::kSkyCacheSettleFrames). A cache already filled for the key and size is read from the second picture, as before.
- Atom Photons: an atom with no jumps shows only the reason (no greyed Emit / Absorb). "Look up a jump (NIST)" shows only with Electrons: Hydrogen-like.
- Lab tabs read Orbital, Atomic, Molecular, Black Hole, Collider (app/shell.cpp labTabText). Saved names (prefs.cpp kLabNames), ids, menu and benchmark keep the old names. The job named app_tabs.cpp; the tab words live in app/shell.cpp.

## Tests run
- New, written first: atom_tests testOffView0128 (anyDotOnPicture = projectCloud on 4000 random cases; hydrogen superposition on the picture at zoom 0, none at zoomForNucleon). orbit_tests testSun0128 (granCell = 0.127.0's copy, 200,000 points, bit for bit). app_tests tab words and unchanged saved names. vk_compare vkSkyCache0127 now steps 5 settle frames (all path 0) before the fill.
- atom_tests 12673/0, orbit_tests 3593/0, app_tests 202671/0. vk_compare_tests with PL_VK_VALIDATION=1: 1000 checks, 0 failed, 0 validation errors. Sky cache: fill 0 px over 8 levels, read 0, brighter 0.
- New UI part check_atom_chip.py:nucleon (ui_atom_card, about 25 s): Quarks layer, cloudOffView=1, picture equal to the full pass (0 of 256,000 px over 8 levels), cloud drawn at Atom zoom, 0 validation errors. 9/0.
- check_orbit_ui.py sun094: 19/0, GPU vs twin 1015 of 334,800 px over 8 levels (the same count as before the change).
- check_shaders.py: 52 shaders, 0 failed. check_shell.py gpuhelper 9/0, gpuhelper_two 5/0, gpuhelper_bh 7/0. check.sh job: quick 19/19 (blackhole_physics 360 s), ui_smoke passed.
- ui.window_resize_kerr on lavapipe (2 fps, 12 sizes): 3 allocations over 1 MB while counted. The cache makes 8 at once, so none of them is the cache.
- check_blackhole.py, all 20 parts (ui_blackhole, ui_blackhole_disc, ui_blackhole_sky): passed.

## Not done
- Needs the owner's PC (pc_tests.ps1 on this release): Sun full-screen fps, Hydrogen-like + Superposition at Nucleon zoom fps (was 170), ui.window_resize_kerr allocations (aim 0), bh.kerr_horizon_360 and idle.bh_live_gas_budget still on the cache, 0 validation errors on AMD.
- No benchmark scene for the nucleon case (no new drawing). ROADMAP line added. The skip covers Cloud 3D only (ROADMAP line).

## References changed on purpose
- test_shell.inc "the tabs' words": Orbit Lab|Atom Lab|Molecule Lab|Black Hole -> Orbital|Atomic|Molecular|Black Hole|Collider (the owner's new tab names).
- vkSkyCache0127: the fill is expected after the settle frames, not at the third picture (the owner asked for the delay).
