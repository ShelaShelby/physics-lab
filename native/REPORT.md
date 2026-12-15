## What changed
- Sandbox uses Orbit Lab’s perspective, momentum, follow glide and zoom to 1.5 radii. Launches intersect the target plane.
- Planets keep their maps through mergers. Shared spin, planet and ring drawing uses the largest apparent star for light.
- Spawn and Sizes are in Controls. Clickable labels separate the inner planets. Added a moving Saturn close-up benchmark.
- The Moon and Europa comparisons capture the same pixels before the UI covers them.

## Tests run
- New Sandbox unit and UI checks failed first on 0.130.0. Its two moon failures reproduced exactly.
- All 36 planets checks passed. Moon 0/464002 and Europa 0/389594 over eight levels. Six other screenshots matched byte for byte.
- All 10 Sandbox checks passed on Mesa Vulkan. Earth follow, zoom and delete had zero validation errors. Checked Saturn and the overview.
- Stopped check.sh job at the 15-minute limit on two CPU cores. Black Hole timed out under load and then passed 1,682 checks.
- All 20 quick tests passed across the runs, including Orbit, Sandbox, N-body and JPL. ui_smoke passed separately.

## Not done
- The owner’s Windows PC is needed for native/tools/pc_tests.ps1, AMD driver checks and refresh-rate measurements.
- Lighting assumes equal stellar surface brightness. Multiple light sources and surface temperatures are Part 2. Tidal shredding is Part 3.

## References changed on purpose
- Updated the exact benchmark order, totals and durations for one more Core scene.
- The moon comparisons previously counted the subject cards, top bar and Legend. Kept every sample and the 1% / 8-level limit.
