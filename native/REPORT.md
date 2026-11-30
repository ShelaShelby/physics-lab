# 0.99.7: the thick disc's surface found by a bracketed search; no size cap on kKerrSkyFS (30 Nov 2026)

## What changed
- disc.h THE SURFACE'S ROOT (CPU and all three shaders, shared GLSL part kSurfRootPart): the first point from the camera with |z| < h(R), searched between the camera (or the crossing before) and each crossing on a cubic model of 1/r, then two exact closed-form values. It replaces the fixed-point steps clamped at phi 0.5 and 1.2 (the folds and horns) and the fall back to the plane past the camera (the diagonal seams).
- THE LAST STRETCH: rays that meet the thick disc without crossing its plane (close to the surface, over the inner disc into the hole) are searched to their end. Probes at the rim wall catch rays that leave through it. The search runs only where |cos theta| <= HeightTable::cosMax.
- Coverage (covW): a neighbour more than R/4 away (a miss, a fold) no longer widens the pixel's radius window, so no black slits in the edge-on band.
- kKerrSkyFS times the moving gas with the radial part at the surface hit, the polar part at the crossing. Single precision found the camera's polar phase with asin near a turning point (5e-4 rad off): now atan(sin, cos).
- check_shaders.py: the kKerrSkyFS size FAIL removed (owner, 30 Nov 2026); sizes printed only. kKerrSkyFS is 185,448 bytes inlined (0.99.6: 100,948).

## Tests run
- testSpinSurface095, 5 new 30 % L_Edd views and an inside check (no miss, at most 0.1 % over 2 px): 0.99.6 failed all 5 (edge on 536 of 1601 within 0.5 px, worst 273 px). Now all 13 views pass, worst 0.05 px, no inside miss.
- toneCompare thick30close / thick30edge / thick30streaks (part skyfull, new; holes and stray pixels on the GPU picture): 0.99.6's shaders 2.2 % and 19.9 % over 8 levels; now 0 % / 0.014 %, no hole, no stray pixel. All 14 old cases pass.
- blackhole_tests 1282 checks passed. check_shaders 47 passed. check_blackhole sky (27 checks, 27 s), skyfull (32, 104 s; 0.99.6: 67 s), edgeon (33) passed. `check.sh job`: 18 quick tests and ui_smoke passed.
- Sky pass time (skytime hook, 1280 x 800, build machine, 0.99.6 shaders against new, 2 interleaved runs): spin -1 %, spingas +2 %, thick +6 %, 30 % close +12 %, 30 % edge on +10 % (limit 15 %).

## Not done
- The fallback (CPU spin table, kKerrFS) keeps the line through each crossing (now its first root): no last stretch, and steps along a 30 % disc's edges close up. On lavapipe the app draws this fallback, so screenshots here show it.
- Not measured here: the larger kKerrSkyFS's pipeline build time and frame time on the Radeon (hardware). The owner: please look at the 30 % close-up and edge-on views (moving gas off and on) on the Radeon, and optionally run pc_tests.ps1 (3c.bh.skytime).
- The sky pass times a last-stretch hit with the polar part at the crossing the ray would make after its end (traceClosed at the hit itself): the ROADMAP line on the polar G stays.

## References changed on purpose
- check_shaders.py: no size FAIL for kKerrSkyFS (owner's decision of 30 Nov 2026, DECISIONS.md). All compile, warning, link and spirv-val checks stay.
- toneCompare's thick05 / thick99 / sky references: the CPU closed forms now give the integrator's surface, so the GPU is compared with the new surface (same 1 % / 8-level limit).
