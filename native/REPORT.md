# 0.98.0: light fixes from the 28 Nov review (Saturn's rings in linear light, Earth's terminator, star and molecule shading) (29 Nov 2026)

## What changed
- Rings: the GPU draws them into the picture's R8G8B8A8_SRGB view (mutable image, format list), premultiplied: I = E + (1 - alpha) I_bg in linear light. The 4-sample average is in linear light. The CPU picture and the processor's triangles use the same model (orbit/ring_light.h). The multisampled picture is now resolved once, at endPicture.
- Rings: light = albedo x shine (an opaque ring lit and seen face-on sends back its albedo). The second albedo / 0.5 and the light / alpha cap are gone. The tint's luminance is divided out. Single scattering and the even phase function are stated in About and Learn.
- Earth's air: its own light uses the flat column's sunlight path 1/mu0, so it is P/4 mu0 X / (1 + mu0 X) (1 - T) and goes to 0 at the terminator. The ground keeps the shell's X0 + X. CPU (shading.h) and GPU (kPlanetFS) changed together.
- Alpha Centauri's stars (kFragmentShader mode 3): Eddington's grey limb darkening 0.4 + 0.6 mu in linear light (render/shading.h starLimbEddington).
- Molecule Lab: space-filling balls (kBlobFS kind 9) and the Density surface (kSurfaceCS, surface_draw.h) are Lambert in linear light, lit from the viewer. No Phong highlights, no 62 % floor.

## Tests run
- New checks failed on the old build: molecule_tests 26 (the surface's 0.62 floor and highlight). Old earthAirLight at mu0 = 1e-6 kept 0.0042-0.0047 at the disc centre and 0.053-0.056 at mu 0.05 (a step). The ring and star checks use new functions and did not compile on it.
- orbit_tests 3207 checks, 0 failed. molecule_tests passed. glsl_shaders passed.
- vk_compare_tests (vulkanTwins rings, surface): rings 1, 2, 4, 0, 1 pixels over 8 levels in the five views (limit 1 %). Surface colours within 6e-7. 0 validation errors.
- By hand: check_orbit_ui.py ringslant (near 119/108/85 against 119/108/85, far within 3 levels), rings, planets (Earth 162 of 61,456 over 8 levels); check_molecule.py cardsurface and the default parts (19 checks) passed.
- `check.sh job`: 18 quick tests and ui_smoke passed (0 validation errors). check_sources skipped (no sources touched).
- Hardware: run pc_tests.ps1 on the owner's PC on the 0.98.0 release (the rings' sRGB view and the surface shaders on Radeon, 255 Hz in orbit.saturn_real_fast and molecule.density).

## Not done
- No GPU picture test for the star disc and the space-filling balls (no CPU twin of those draws). Their shader text is checked in orbit_tests.
- The fact sheet does not define its ring albedo. The app takes it as an opaque ring's face-on reflectance (ROADMAP, source needed).

## References changed on purpose
- test_rings075.inc and test_review0752.inc: a band's light is albedo x shine (was albedo / 0.5 x shine), uncapped. The far-camera levels are encode(tint x light) over black. saturnDrawnBandsFlat (test-only) no longer merges bins: a merge's 0.004 is 13 levels near black in linear light.
- check_orbit_ui.py ringslant: the expected pixel is the linear light, encoded once (was alpha x the encoded tint x min(1, k)).
- test_review085.inc R1: the rings' shader text check looks for "(shine * uLightK)".
