#!/usr/bin/env python3
"""Compiles every GLSL shader of the renderer (src/render/shaders.h) with glslang: the vertex and fragment shaders as GLSL 330 core, alone and linked in the pairs the renderer links,
and (0.13 stage 2) the compute shaders (names ending in CS) as GLSL 430 core.

A shader that does not compile (0.55.7: or gives a warning; a compute shader also as SPIR-V for glslang's OpenGL target (a deeper check of the code), validated by spirv-val when installed), or a pair
whose outputs and inputs do not match, fails the test. glslang is the Khronos reference compiler: it needs no graphics card.
(It checks the language; what a GPU's own driver does with the shader is only tested on a real PC.)

Usage: check_shaders.py path/to/shaders.h
Exit codes: 0 all compile, 1 a shader failed, 77 glslang not installed (ctest shows "skipped"; set PL_REQUIRE_GLSLANG=1 to make that a failure instead).
"""
import os, re, shutil, subprocess, sys, tempfile

# the pairs renderer2d.cpp links, in init()
PAIRS = [("kVertexShader", "kFragmentShader"), ("kSquareVS", "kSquareFS"), ("kBlobVS", "kBlobFS"), ("kCompositeVS", "kCompositeFS"), ("kCompositeVS", "kCloudCompositeFS"),
         ("kCompositeVS", "kGrayFS"), ("kVertexShader", "kPlanetFS"), ("kChartVS", "kFragmentShader"),
         ("kCloudVS", "kBlobFS"), ("kCloudGridVS", "kCloudGridFS"),   # 0.46: the GPU cloud and its brightness grid
         ("kCompositeVS", "kLensFS"),
         ("kCompositeVS", "kKerrFS"),   # 0.55.0: the Black Hole Lab's bent sky
         ("kCompositeVS", "kKerrSkyTinyFS"), ("kCompositeVS", "kKerrSkyMathFS"), ("kCompositeVS", "kKerrSkyFS"), ("kCompositeVS", "kMaxDownFS"),   # 0.56.0: the spinning hole per pixel
         ("kMolDotVS", "kBlobFS"), ("kMolGridVS", "kCloudGridFS"),   # 0.57.1: the Molecule Lab's Density cloud on the card
         ("kVertexShader", "kRingsFS"),   # 0.64.0: Saturn's rings per pixel
         ("kCompositeVS", "kGlareLevelFS"), ("kCompositeVS", "kGlareSumFS"),   # 0.85.5: the glare veil on the GPU
         ("kCompositeVS", "kKerrSkyCachePopFS"), ("kCompositeVS", "kKerrSkyCacheShadeFS")]   # 0.127.0: the sky pass's cache

# 0.56.0: shaders the renderer puts together from pieces (render/kerr_sky.cpp, the same order); a piece's name ends in "Part"
ASSEMBLED = {"kKerrSkyMathFS": ["kKerrSkyHeadPart", "kEllipticPart", "kKerrSkyMathPart"],
             "kKerrSkyFS": ["kKerrSkyHeadPart", "kSurfRootPart", "kEllipticPart", "kKerrSkyTracePart", "kGasPart", "kDiscLightPart", "kKerrSkyMainPart"],
             "kLensFS": ["kLensHeadPart", "kSurfRootPart", "kGasPart", "kDiscLightPart", "kLensMainPart"],   # 0.72.0: the moving gas (kGasPart) in both
             "kKerrFS": ["kKerrHeadPart", "kSurfRootPart", "kDiscLightPart", "kKerrMainPart"],   # 0.87.0: the disc's real light (kDiscLightPart) in all three
             # 0.64.0: Saturn's rings per pixel (Vulkan) and their probe (the start-up check)
             "kRingsFS": ["kRingsHeadFSPart", "kRingsPart", "kRingsMainFSPart"], "kRingsProbeCS": ["kRingsHeadCSPart", "kRingsPart", "kRingsMainCSPart"],
             "kLinesCS": ["kLinesHeadCSPart", "kLinesPart", "kLinesMainCSPart"],   # 0.68.0: the Orbit Lab's lines
             "kGlareLevelFS": ["kGlareHeadPart", "kGlareLevelPart"], "kGlareSumFS": ["kGlareHeadPart", "kGlareCoarsePart", "kGlareSumPart"],
             "kGlareFineFS": ["kGlareHeadPart", "kGlareFinePart", "kGlareSumPart"], "kGlareGeoFS": ["kGlareHeadPart", "kGlareGeoPart"],   # 0.85.5: the glare veil on the GPU
             # 0.127.0: the sky pass's cache (shaders.h kKerrSkyCachePopPart, kKerrSkyCacheShadePart): kKerrSkyFS's ray into 8 targets, then the picture from them
             "kKerrSkyCachePopFS": ["kKerrSkyCacheHeadPart", "kSurfRootPart", "kEllipticPart", "kKerrSkyTracePart", "kKerrSkyCachePopPart"],
             "kKerrSkyCacheShadeFS": ["kKerrSkyCacheShadeHeadPart", "kGasPart", "kDiscLightPart", "kKerrSkyCacheShadePart"]}
# 0.127.0: GLSL 420 core (packHalf2x16, unpackHalf2x16): the sky cache's two shaders
V420 = {"kKerrSkyCachePopFS", "kKerrSkyCacheShadeFS"}
# 0.68.0: shaders written for Vulkan only (GLSL 450 with descriptor sets), compiled here as the build does (glslang -V, relaxed rules, the loose uniforms in a block)
VULKAN_ONLY = {"kLinesVS": ["kLinesHeadVSPart", "kLinesPart", "kLinesMainVSPart"], "kSurfaceVS": ["kSurfaceVSHeadPart", "kSurfaceVSMainPart"]}
# 0.56.0, SIZE: every shader's SPIR-V (glslang's OpenGL target) is measured as glslang writes it and with its size optimiser (-Os: every function inlined, as
# a driver does) and printed. 0.56.0 to 0.99.6 failed kKerrSkyFS above a cap (0.56.0: SPIRV_ROOM x the largest inlined shader known to run; 0.72.0:
# SKY_ROOM x 0.71.0's 67836 bytes, and SKY_TABLE x kKerrTableCS). The cap came from the 0.55.6 crash of kKerrTableCS at link on the owner's card.
# 0.99.7 (owner's decision of 30 Nov 2026, DECISIONS.md): the cap is removed. That crash was not caused by size (ROADMAP, the owner's 0.68.1 log). Since
# 0.67.0 a helper process makes every new pipeline first (a driver that dies at link takes the helper down, not the app). 0.99.6's kKerrSkyFS (100,948
# bytes inlined) runs on the owner's Radeon RX 9060 XT. The sizes stay printed, for information only.

def main():
    if len(sys.argv) != 2:
        print(__doc__); return 1
    tool = os.environ.get("PL_GLSLANG") or shutil.which("glslangValidator") or shutil.which("glslang")
    if not tool:
        msg = "glslangValidator not found (apt install glslang-tools)"
        if os.environ.get("PL_REQUIRE_GLSLANG") == "1":
            print("FAIL: " + msg); return 1
        print("SKIPPED: " + msg); return 77
    src = open(sys.argv[1], encoding="utf-8").read()
    shaders = dict((m.group(1), m.group(2)) for m in re.finditer(r'static const char\* const (k\w+) = R"\((.*?)\)";', src, re.S))
    for name, parts in ASSEMBLED.items():
        missing = [q for q in parts if q not in shaders]
        if missing:
            print("FAIL %s: pieces missing: %s" % (name, missing)); return 1
        shaders[name] = "".join(shaders[q] for q in parts)
    vk_only = {}
    for name, parts in VULKAN_ONLY.items():
        missing = [q for q in parts if q not in shaders]
        if missing:
            print("FAIL %s: pieces missing: %s" % (name, missing)); return 1
        vk_only[name] = "".join(shaders[q] for q in parts)
    for q in [n for n in shaders if n.endswith("Part")]:
        del shaders[q]
    names = sorted(shaders)
    sizes, inlined = {}, {}
    failed = 0
    if len(shaders) < 15 or sum(n.endswith("CS") for n in shaders) < 4:
        print("FAIL: found only %d shaders in %s (expected at least 15, four of them compute shaders)" % (len(shaders), sys.argv[1])); return 1
    with tempfile.TemporaryDirectory() as d:
        paths = {}
        for n in names:
            kind = "comp" if n.endswith("CS") else "vert" if n.endswith("VS") or n == "kVertexShader" else "frag"
            # 0.111.0: the lens pass is 400: its shadow edge needs `precise`, or the Radeon driver joins the edge's two parts and loses the second
            want = "#version 430 core\n" if kind == "comp" else "#version 420 core\n" if n in V420 else "#version 400 core\n" if "precise float" in shaders[n] else "#version 330 core\n"
            if not shaders[n].startswith(want):
                print("FAIL %s: does not start with '%s'" % (n, want.strip())); failed += 1
            p = os.path.join(d, n + "." + kind)
            open(p, "w", encoding="utf-8").write(shaders[n])
            paths[n] = p
            r = subprocess.run([tool, p], capture_output=True, text=True)
            if r.returncode != 0:
                print("FAIL %s:\n%s%s" % (n, r.stdout, r.stderr)); failed += 1
            elif "WARNING" in r.stdout + r.stderr:            # 0.55.7: a warning fails too (a stricter driver may reject what glslang only warns about)
                print("FAIL %s (a warning):\n%s%s" % (n, r.stdout, r.stderr)); failed += 1
            else:
                print("ok   %s (GLSL %s core)" % (n, want.split()[1]))
            for opt, into in (([], sizes), (["-Os"], inlined)):   # 0.56.0: the size of each as SPIR-V for OpenGL, plain and inlined
                spv = os.path.join(d, n + ".size.spv")
                r = subprocess.run([tool, "-G", "--aml", "--amb"] + opt + ["-o", spv, p], capture_output=True, text=True)
                if r.returncode == 0 and os.path.exists(spv):
                    into[n] = os.path.getsize(spv)
            if kind == "comp":
                # 0.55.7: the compute shaders also through glslang's whole compiler into SPIR-V for OpenGL (uniforms and buffers given places automatically)
                # and, if spirv-val is installed, that SPIR-V validated: a deeper check of the code than the front end's (types, control flow, doubles)
                spv = os.path.join(d, n + ".spv")
                r = subprocess.run([tool, "-G", "--aml", "--amb", "-o", spv, p], capture_output=True, text=True)
                val = shutil.which("spirv-val")
                v = subprocess.run([val, "--target-env", "opengl4.5", spv], capture_output=True, text=True) if r.returncode == 0 and val else None
                if r.returncode != 0 or "WARNING" in r.stdout + r.stderr or (v is not None and v.returncode != 0):
                    print("FAIL %s as SPIR-V:\n%s%s%s" % (n, r.stdout, r.stderr, (v.stdout + v.stderr) if v else "")); failed += 1
                else:
                    print("ok   %s as SPIR-V for OpenGL%s" % (n, ", validated by spirv-val" if v else " (spirv-val not installed)"))
        for n, text in sorted(vk_only.items()):             # 0.68.0
            p = os.path.join(d, n + ".vk.vert")
            open(p, "w", encoding="utf-8").write(text)
            spv = os.path.join(d, n + ".vk.spv")
            r = subprocess.run([tool, "-V", "-R", "--aml", "--amb", "--sdub", "uDefault", "0", "2", "--target-env", "vulkan1.0", "-S", "vert", "-o", spv, p], capture_output=True, text=True)
            if r.returncode != 0 or "WARNING" in r.stdout + r.stderr:
                print("FAIL %s (Vulkan GLSL):\n%s%s" % (n, r.stdout, r.stderr)); failed += 1
            else:
                print("ok   %s (Vulkan GLSL 450, as SPIR-V)" % n)
        for v, f in PAIRS:
            r = subprocess.run([tool, "-l", paths[v], paths[f]], capture_output=True, text=True)
            if r.returncode != 0:
                print("FAIL link %s + %s:\n%s%s" % (v, f, r.stdout, r.stderr)); failed += 1
            else:
                print("ok   link %s + %s" % (v, f))
    if inlined:
        print("SPIR-V sizes in bytes, plain / inlined (for information): " + ", ".join("%s %d / %d" % (n, sizes.get(n, 0), inlined[n]) for n in sorted(inlined, key=inlined.get, reverse=True)))
    print("%d shaders, %d failed" % (len(shaders), failed))
    return 1 if failed else 0

sys.exit(main())
