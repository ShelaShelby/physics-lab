# 0.99.3: Orbit Lab balls through the 3D pinhole, linear-light edges, albedo before the mips, round rings (29 Nov 2026)

## What changed
- kPlanetFS (uPersp) and render/ellipsoid.h: in 3D each ball's ray comes from the camera through the pixel (orbit/camera.h ballPerspective). Outline, visible cap, cos e = n . v, the Moon's phase, Saturn's law, the air and the eclipse point follow it. 2D keeps (0, 0, 0, 1), the same numbers as 0.99.2. The square grows to hold the outline off the axis.
- The rings' halves split at the ball's polar plane from the camera (orbit/ring_draw.h ringSplitPlane), on the GPU per pixel and on the CPU by an exact cut. A front point is never hidden by the ball. The GPU's radius is exact (length(q)). The CPU takes chords within 0.05 px (0.002 px for the start-up check's reference).
- Balls (kPlanetFS), Renderer2D::sphere and sunDisc (kFragmentShader modes 2, 3) and the Space-filling spheres (kBlobFS kind 9) are drawn through the picture's sRGB view: their edges blend in linear light. A run of them shares one linear pass. In a layer they keep the sRGB path.
- render/planet_maps.h albedoPrescale: the albedo factor and clip are applied to the texels at upload, before the GPU makes the mip levels. Ganymede at mip level 6: mean 0.72197, the clipped texels' mean 0.72189, 0.99.2's shader 0.76820.
- check_blackhole.py whiteout: bh_wo_m87feed counts frames from 23, after the click on Feeding (+12 stops before it is white by design since 0.99.0), and settles from frame 87 to keep 64 counted frames.

## Tests run
- New testPerspective0993 (orbit): outline at Zc = 2.5 R is 1.0910895 x the orthographic one (1 / sqrt(1 - 0.16)), cos e -> 0 there (1.6e-5 off the axis, turned, flattened), rays asin(R / L) from the middle (7.8e-16 rad). 0.99.2 drew the limb at 1.0, where the camera sees cos e = 0.371. Ring split: 0 of 1461 hidden points in front (0.99.2's rule: 6). Mip: as above. orbit: 3251 checks, 0 failed.
- vk_cards (vk_compare_tests): 768 checks, 0 failed. Rings probe, five views: at most 7 of 39432 pixels over 8 levels (0.02 %). With exact circles against the 128 chords: up to 2.9 %.
- check_orbit_ui.py planets (30 checks, new 3D Jupiter case 911 of 362880 pixels, 0.25 %), review085 (35), rings (4), ringslant (7), airedge (2): 0 failed. check_molecule.py: 19 checks, 0 failed. check_shaders.py: 47, 0 failed.
- check_blackhole.py whiteout: 4 checks, 0 failed (bh_wo_m87feed from frame 23: no frame over 30 %). Counting from frame 23 alone left 48 frames (worst 24.1 %), under the 64 every run needs, so the run settles from frame 87. `check.sh job`: 18 quick tests and ui_smoke passed.
- Hardware: run pc_tests.ps1 on the owner's PC on the 0.99.3 release (kPlanetFS, kRingsPart, kFragmentShader and kBlobFS changed, and balls now draw in a linear pass: the benchmark's orbit scenes).

## Not done
- The Sun's ball (sunBall) stays orthographic in 3D: its outline is at most 0.3 degrees across from 1 au. Hit areas, far markers and the moons' backing disc keep the round outline.
- The prescaled maps are 8-bit again: each texel moves by at most half a step of its code.

## References changed on purpose
- check_blackhole.py bh_wo_m87feed: frames before the click are no longer counted (reason above). planet_picture.cpp reads PLPLANETX's new fields (pinhole, half side).
