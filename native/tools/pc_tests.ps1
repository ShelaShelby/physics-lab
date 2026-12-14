# pc_tests.ps1 (0.85.1; 0.124.0: the benchmark parts read the result's .json): the checks that need real hardware, run on the owner's PC from one folder.
# Needs only Windows PowerShell 5.1 and the .NET Framework that comes with Windows. Installs nothing.
#
# Put PhysicsLab.exe (from PhysicsLab-windows-x64.zip) and the files of PhysicsLab-tests-windows-x64.zip in one folder, then:
#   powershell -ExecutionPolicy Bypass -File pc_tests.ps1                 (every part)
#   powershell -ExecutionPolicy Bypass -Command "& ./pc_tests.ps1 -Parts smoke,bh"   (some parts)
# Parts: device, smoke, vkcards, bh, planets, bench, items, logs, validation. Default: all of them, in that order.
# Writes results\pc-results.txt (one line per check: PASS, FAIL or INFO) and each run's output beside it.
# The app runs with its own settings file in results\ (PL_SETTINGS), so the owner's settings are never read or changed.
# No single app start runs longer than 14 minutes. The benchmark has its own limit (20 minutes here).
# -Baseline <prior.json>: the bench part compares its result with an earlier one (the app's Compare rules: tools/bench_diff.py, src/app/bench_json.cpp).
param(
    [string]$Folder = $PSScriptRoot,
    [string[]]$Parts = @('device', 'smoke', 'vkcards', 'bh', 'planets', 'bench', 'items', 'logs', 'validation'),
    [int]$Width = 1280,
    [int]$Height = 800,
    [string]$WindowAt = '',     # "x,y": where the app's windows open (another monitor, so the owner can keep using his main one); default: centred
    [switch]$NoKeys,             # skip the full-screen check (it presses F11 through Windows and takes the focus)
    [string]$Baseline = '',      # an earlier benchmark .json (schema 2) to compare the bench part's result with
    [string]$BenchProfile = 'full'   # the bench part's profile: quick, standard or full
)
$ErrorActionPreference = 'Stop'
$Parts = @($Parts | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim() } | Where-Object { $_ })   # (-File passes "a,b" as one string)
$inv = [System.Globalization.CultureInfo]::InvariantCulture
$app = Join-Path $Folder 'PhysicsLab.exe'
$res = Join-Path $Folder 'results'
New-Item -ItemType Directory -Force $res | Out-Null
$summary = Join-Path $res 'pc-results.txt'
$script:nPass = 0; $script:nFail = 0

function Write-Line([string]$s) { Add-Content -Path $summary -Value $s -Encoding UTF8; Write-Host $s }
function Add-Check([string]$id, [bool]$ok, [string]$what) {
    if ($ok) { $script:nPass++; Write-Line "PASS $id  $what" } else { $script:nFail++; Write-Line "FAIL $id  $what" }
}
function Add-Info([string]$id, [string]$what) { Write-Line "INFO $id  $what" }

# ---- the picture helper: BMP reading and the comparisons (compiled from this text by the .NET Framework, no install) ----
Add-Type -TypeDefinition @'
using System;
using System.IO;
using System.Collections.Generic;
public class PlBmp {
    public int W, H, Bpp, Stride, Off; public bool BottomUp; public byte[] D;
    public PlBmp(string path) {
        D = File.ReadAllBytes(path);
        Off = BitConverter.ToInt32(D, 10); W = BitConverter.ToInt32(D, 18); int h = BitConverter.ToInt32(D, 22);
        Bpp = BitConverter.ToInt16(D, 28) / 8; Stride = (W * Bpp + 3) / 4 * 4; BottomUp = h > 0; H = Math.Abs(h);
    }
    public int Px(int x, int y, int c) {   // c: 0 R, 1 G, 2 B
        int row = BottomUp ? (H - 1 - y) : y;
        return D[Off + row * Stride + x * Bpp + (2 - c)];
    }
    // ui_smoke's test (check_shell.py part_smoke): the middle of the picture, every second pixel; colours and samples away from the main colour
    // 0.111.0: counted on a fixed grid of 224 x 160 cells (at 1280 x 800 one sample each, the old rule): a 1-pixel line covers a smaller share of a larger
    // window's pixels, so the correct Orbit Lab picture had 6.3 % at 2560 x 1369 against 9.9 % at 1280 x 800. A cell counts when a sample in it is away.
    public static int[] Smoke(string path) {
        PlBmp b = new PlBmp(path);
        const int NX = 224, NY = 160;
        Dictionary<int, int> counts = new Dictionary<int, int>(); List<int> px = new List<int>(), cell = new List<int>();
        int x0 = (int)(0.25 * b.W), x1 = (int)(0.6 * b.W), y0 = (int)(0.3 * b.H), y1 = (int)(0.7 * b.H);
        for (int y = y0; y < y1; y += 2)
            for (int x = x0; x < x1; x += 2) {
                int c = (b.Px(x, y, 0) << 16) | (b.Px(x, y, 1) << 8) | b.Px(x, y, 2);
                px.Add(c); cell.Add((int)((long)(y - y0) * NY / (y1 - y0)) * NX + (int)((long)(x - x0) * NX / (x1 - x0)));
                int n; counts.TryGetValue(c, out n); counts[c] = n + 1;
            }
        int mode = 0, best = -1;
        foreach (KeyValuePair<int, int> kv in counts) if (kv.Value > best) { best = kv.Value; mode = kv.Key; }
        bool[] seen = new bool[NX * NY], away = new bool[NX * NY];
        for (int i = 0; i < px.Count; i++) {
            int c = px[i]; seen[cell[i]] = true;
            int d = Math.Max(Math.Abs(((c >> 16) & 255) - ((mode >> 16) & 255)), Math.Max(Math.Abs(((c >> 8) & 255) - ((mode >> 8) & 255)), Math.Abs((c & 255) - (mode & 255))));
            if (d > 24) away[cell[i]] = true;
        }
        int off = 0, all = 0;
        for (int i = 0; i < seen.Length; i++) { if (seen[i]) all++; if (away[i]) off++; }
        return new int[] { counts.Count, off, all };
    }
    // check_orbit_ui.py compare_cpu: the GPU's picture against planet_picture's (a text header "x w h x0 y0", then RGBA); pixels over 8 levels in a channel
    public static int[] CompareCpu(string bin, string bmp) {
        byte[] d = File.ReadAllBytes(bin);
        int nl = Array.IndexOf(d, (byte)10);
        string[] head = System.Text.Encoding.ASCII.GetString(d, 0, nl).Split(new char[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
        int w = int.Parse(head[1]), h = int.Parse(head[2]), x0 = int.Parse(head[3]), y0 = int.Parse(head[4]);
        PlBmp b = new PlBmp(bmp);
        int n = 0, bad = 0, worst = 0;
        for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
            int o = nl + 1 + 4 * (j * w + i);
            if (d[o + 3] == 0) continue;
            int x = x0 + i, y = y0 + j;
            if (x < 0 || y < 0 || x >= b.W || y >= b.H) continue;
            int m = 0;
            for (int c = 0; c < 3; c++) m = Math.Max(m, Math.Abs(b.Px(x, y, c) - d[o + c]));
            n++; if (m > worst) worst = m; if (m > 8) bad++;
        }
        return new int[] { n, bad, worst };
    }
}
'@

# ---- one start of a program, with a time limit; stdout and stderr to files ----
function Invoke-Tool([string]$exe, [string[]]$argList, [string]$name, [hashtable]$envs, [int]$limitS, [string]$cwd, [string]$stopOn = $null) {
    $outF = Join-Path $res "$name.out.txt"; $errF = Join-Path $res "$name.err.txt"
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $exe
    $psi.Arguments = ($argList | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }) -join ' '
    $psi.UseShellExecute = $false; $psi.RedirectStandardOutput = $true; $psi.RedirectStandardError = $true
    $psi.WorkingDirectory = $(if ($cwd) { $cwd } else { $res })
    foreach ($k in @($psi.EnvironmentVariables.Keys)) { if ($k -like 'PL_*') { $psi.EnvironmentVariables.Remove($k) } }
    if ($envs) { foreach ($k in $envs.Keys) { $psi.EnvironmentVariables[$k] = [string]$envs[$k] } }
    $p = New-Object System.Diagnostics.Process
    $p.StartInfo = $psi
    $t0 = Get-Date
    $sbo = New-Object System.Text.StringBuilder; $sbe = New-Object System.Text.StringBuilder
    $eo = Register-ObjectEvent $p OutputDataReceived -MessageData $sbo -Action { if ($null -ne $EventArgs.Data) { [void]$Event.MessageData.AppendLine($EventArgs.Data) } }
    $ee = Register-ObjectEvent $p ErrorDataReceived -MessageData $sbe -Action { if ($null -ne $EventArgs.Data) { [void]$Event.MessageData.AppendLine($EventArgs.Data) } }
    [void]$p.Start(); $p.BeginOutputReadLine(); $p.BeginErrorReadLine()
    # stopOn: a file pattern in the working folder; the app is closed 5 s after such a file appears (the benchmark: its saved result)
    $done = $false; $deadline = (Get-Date).AddSeconds($limitS)
    while ((Get-Date) -lt $deadline) {
        if ($p.WaitForExit(1000)) { $done = $true; break }
        if ($stopOn -and (Get-ChildItem $psi.WorkingDirectory -Filter $stopOn -ErrorAction SilentlyContinue)) { Start-Sleep 5; if (-not $p.HasExited) { [void]$p.CloseMainWindow(); if (-not $p.WaitForExit(15000)) { try { $p.Kill() } catch {} } }; $done = $true; break }
    }
    if (-not $done) { try { $p.Kill() } catch {} }
    $p.WaitForExit(10000) | Out-Null; $p.WaitForExit()
    Unregister-Event -SourceIdentifier $eo.Name; Unregister-Event -SourceIdentifier $ee.Name
    $out = $sbo.ToString(); $err = $sbe.ToString()
    [System.IO.File]::WriteAllText($outF, $out); [System.IO.File]::WriteAllText($errF, $err)
    return [pscustomobject]@{ Out = $out; Err = $err; Code = $(if ($done) { $p.ExitCode } else { $null }); TimedOut = -not $done; Seconds = ((Get-Date) - $t0).TotalSeconds }
}

# the app, as tests/shell_lib.py starts it (its own settings file, a fixed frame time, the screenshot of the last frame), on the real window and driver
function Invoke-App([string]$name, [hashtable]$extra, [int]$frames = 60, [int]$limitS = 840) {
    $hd = Join-Path $res "home_$name"
    if (Test-Path $hd) { Remove-Item -Recurse -Force $hd }
    New-Item -ItemType Directory -Force $hd | Out-Null
    $bmp = Join-Path $res "$name.bmp"
    if ($WindowAt) { Set-Content -Path (Join-Path $hd 'settings.txt') -Value "window=$Width,$Height,$WindowAt,0" -Encoding ASCII }
    if (Test-Path $bmp) { Remove-Item -Force $bmp }
    $e = @{ PL_SETTINGS = (Join-Path $hd 'settings.txt'); PL_SHOT_DIR = $hd; PL_WINDOW = "${Width}x${Height}"; PL_MOTION = 'on'; PL_FIXED_DT = '0.016';
            PL_DYK_FIRST = '3'; PL_DATE = '2026-10-05'; PL_EXIT_AFTER_FRAMES = "$frames"; PL_THEME = 'dark'; PL_LOG_SHELL = '1'; PL_PANELS = 'atom.card=o';
            PL_NO_GPU_HELPER = '1'; PL_SCREENSHOT = $bmp }
    if ($extra) { foreach ($k in $extra.Keys) { if ($null -eq $extra[$k]) { $e.Remove($k) } else { $e[$k] = $extra[$k] } } }
    $r = Invoke-Tool $app @() $name $e $limitS $hd
    $r | Add-Member Bmp $bmp
    $r | Add-Member Home $hd
    $r | Add-Member Log (Join-Path $hd 'gpu-paths-log.txt')
    return $r
}

function Get-Rows([string]$text, [string]$tag) {   # "TAG k=v k=v" lines as hashtables
    $rows = @()
    foreach ($ln in ($text -split "`r?`n")) {
        if ($ln.StartsWith("$tag ")) {
            $h = @{}
            foreach ($kv in ($ln.Substring($tag.Length + 1) -split '\s+')) { $i = $kv.IndexOf('='); if ($i -gt 0) { $h[$kv.Substring(0, $i)] = $kv.Substring($i + 1) } }
            $rows += , $h
        }
    }
    return , $rows
}
function N([string]$s) { return [double]::Parse($s, $inv) }

Set-Content -Path $summary -Value "Physics Lab hardware checks, $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')" -Encoding UTF8
if (-not (Test-Path $app)) { Add-Check 'setup' $false "PhysicsLab.exe is not in $Folder"; exit 1 }
Add-Info 'setup' ("PhysicsLab.exe " + (Get-Item $app).VersionInfo.ProductVersion + ", " + (Get-Item $app).LastWriteTime.ToString('yyyy-MM-dd HH:mm'))

# ---- 3a: the device ----
if ($Parts -contains 'device') {
    foreach ($g in (Get-CimInstance Win32_VideoController)) {
        Add-Info 'device' ("Windows: $($g.Name), driver $($g.DriverVersion), " + $(if ($g.CurrentRefreshRate) { "$($g.CurrentHorizontalResolution) x $($g.CurrentVerticalResolution) at $($g.CurrentRefreshRate) Hz" } else { 'no screen' }))
    }
    $vi = Join-Path $env:WINDIR 'System32\vulkaninfo.exe'
    if (Test-Path $vi) {
        $r = Invoke-Tool $vi @('--summary') 'vulkaninfo' @{} 120 $res
        foreach ($ln in ($r.Out -split "`r?`n")) { if ($ln -match '^\s*(deviceName|deviceType|apiVersion|driverVersion|driverName|driverInfo)\s*=') { Add-Info 'device' ("vulkaninfo: " + $ln.Trim()) } }
    } else { Add-Info 'device' 'vulkaninfo.exe not found' }
    try { $py = (& python.exe --version) 2>&1 } catch { $py = 'none' }   # (0.111.0: .exe: a shell script named python in PATH opened Windows' "Select an app" window)
    Add-Info 'device' ("python --version: $py")
}

# ---- 3b: start, each lab draws, clean exit (ui_smoke, without the validation layers unless installed) ----
# 0.100.3: the Atom Lab at zoom 1.2, as ui_smoke (check_shell.py SMOKE_LABS): the same scene as the check it repeats
$labs = [ordered]@{ orbit = @{}; atom = @{ PL_ATOM = '1'; PL_ATOM_SET = 'zoom=1.2' }; molecule = @{ PL_MOLECULE = 'H2O' }; blackhole = @{ PL_BLACKHOLE = '1' } }
if ($Parts -contains 'smoke') {
    foreach ($lab in $labs.Keys) {
        # (0.111.0: the picture once the card programs are made, not after a fixed 30 frames: an empty driver cache made this fail; at most 6000 frames.
        # PL_SMOKE_EMPTY=1, by hand: no picture is drawn, and the "draws" checks must then FAIL)
        $se = @{ PL_GUARD_SETTLE = '30:60' }; foreach ($k in $labs[$lab].Keys) { $se[$k] = $labs[$lab][$k] }
        if ($env:PL_SMOKE_EMPTY) { $se['PL_NO_PICTURE'] = '1' }
        $r = Invoke-App "smoke_$lab" $se 6000 300
        $vk = ($r.Out -split "`r?`n" | Where-Object { $_.StartsWith('Vulkan: ') } | Select-Object -First 1)
        Add-Check "3b.smoke.$lab.start" ($r.Code -eq 0 -and $vk) "the app started on Vulkan and ended with exit code 0 (exit $($r.Code), $([math]::Round($r.Seconds,1)) s): $vk"
        if (Test-Path $r.Bmp) {
            $s = [PlBmp]::Smoke($r.Bmp)
            Add-Check "3b.smoke.$lab.draws" ($s[0] -ge 20 -and $s[1] -ge 0.08 * $s[2]) "the frame is not empty ($($s[0]) colours, $($s[1]) of $($s[2]) places away from the main colour)"
        } else { Add-Check "3b.smoke.$lab.draws" $false 'the frame was read back (no picture saved)' }
    }
}

# ---- 3c: the GPU against the CPU: the card programs and the renderer's pictures (vk_compare_tests) ----
if ($Parts -contains 'vkcards') {
    $vc = Join-Path $Folder 'vk_compare_tests.exe'
    if (Test-Path $vc) {
        $pics = Join-Path $res 'vk_pictures'; New-Item -ItemType Directory -Force $pics | Out-Null
        $r = Invoke-Tool $vc @($pics) 'vk_compare_tests' @{} 840 $res
        $dev = ($r.Out -split "`r?`n" | Where-Object { $_.StartsWith('Vulkan: ') } | Select-Object -First 1)
        $sum = ($r.Out -split "`r?`n" | Where-Object { $_ -match '^\d+ Vulkan checks, \d+ failed' } | Select-Object -Last 1)
        Add-Info '3c.vkcards' "$dev"
        foreach ($ln in ($r.Out -split "`r?`n" | Where-Object { $_ -match '^\s*FAIL' })) { Add-Info '3c.vkcards' $ln.Trim() }
        # 0.85.2: the tests print "PART <name>" before each part, unbuffered: the last one is the part it ended in (the one it crashed in, if it crashed)
        $lastPart = ($r.Out -split "`r?`n" | Where-Object { $_.StartsWith('PART ') } | Select-Object -Last 1)
        if ($lastPart) { Add-Info '3c.vkcards' "last part begun: $($lastPart.Substring(5))" }
        Add-Check '3c.vkcards' ($r.Code -eq 0 -and $sum -match ', 0 failed') "vk_compare_tests: $sum (exit $($r.Code), $([math]::Round($r.Seconds,1)) s)"
    } else { Add-Check '3c.vkcards' $false 'vk_compare_tests.exe is not in the folder' }
}

# ---- 3c, 3e, 3f: the Black Hole Lab's card against its CPU references (check_blackhole.py sky, precision, edgeon) ----
$GL = @{ PL_NEWUI = 'on'; PL_DRAWSTAT = '1'; PL_FACTS = 'off'; PL_BH_GAS = 'off'; PL_BLACKHOLE = '1' }
function Merge($a, $b) { $h = @{}; foreach ($k in $a.Keys) { $h[$k] = $a[$k] }; foreach ($k in $b.Keys) { $h[$k] = $b[$k] }; return $h }
if ($Parts -contains 'bh') {
    # the camera curve (PLBHTONE), with close, closespin, pole and closetable (0.84.0), and the sky at the owner's window size
    $r = Invoke-App 'bh_sky' (Merge $GL @{ PL_BH_COMPARE = 'sky' }) 1 840
    Add-Check '3c.bh.sky.run' ($r.Code -eq 0) "the sky comparison ran (exit $($r.Code), $([math]::Round($r.Seconds,1)) s)"
    $c = Get-Rows $r.Out 'PLBHSKYCHECK'
    Add-Check '3c.bh.sky.startup' ($c.Count -ge 1 -and $c[0]['ok'] -eq '1') "the sky's start-up check passes on this driver"
    $tn = Get-Rows $r.Out 'PLBHSKYCHECKTONE'
    Add-Check '3c.bh.sky.tonecheck' ($tn.Count -ge 1 -and $tn[0]['bad'] -eq '0') "the start-up check's camera curve: every probe pixel within its limit ($(if ($tn.Count) { $tn[0]['bad'] + ' of ' + $tn[0]['px'] + ' over' }))"
    # (0.100.0: the rules of check_blackhole.py part_sky: spin99rim's floor 20000; thick30streaks and spin99gasclose have no reference for their light, so
    # no stray or untimed pixel is their check; the thick30 and spin99 cases also no hole, stray, bleed or spot. 0.99.9's release judged all by the share)
    foreach ($x in (Get-Rows $r.Out 'PLBHTONE')) {
        $cs = $x['case']
        $floor = $(if ($cs -eq 'close') { 2000 } elseif ($cs -eq 'spin99rim') { 20000 } else { 50000 })
        if ($cs -eq 'thick30streaks' -or $cs -eq 'spin99gasclose') {
            Add-Check "3c.bh.tone.$cs" ($x['ok'] -eq '1' -and [int]$x['pixels'] -gt $floor -and $x['stray'] -eq '0' -and $x['untimed'] -eq '0') "the camera curve's picture (moving gas, no reference for its light): $($x['stray']) stray, $($x['untimed']) untimed of $($x['pixels']) disc pixels (holes $($x['holes']): the streaks' own dark lanes)"
            continue
        }
        Add-Check "3c.bh.tone.$cs" ($x['ok'] -eq '1' -and [int]$x['pixels'] -gt $floor -and (N $x['share']) -le 0.01) "the camera curve's picture: $($x['over8']) of $($x['pixels']) disc pixels over 8 levels (max $($x['maxdiff']))"
        if ($cs.StartsWith('thick30') -or $cs.StartsWith('spin99')) {
            Add-Check "3c.bh.tone.$cs.clean" ($x['holes'] -eq '0' -and $x['stray'] -eq '0' -and $x['bleed'] -eq '0' -and $x['spots'] -eq '0') "no hole, stray, bleed or spot pixel ($($x['holes']) holes, $($x['stray']) stray, $($x['bleed']) bleed, $($x['spots']) spots)"
        }
    }
    foreach ($x in (Get-Rows $r.Out 'PLBHSKYPIC')) {
        $kvs = ($x.Keys | Sort-Object | ForEach-Object { "$_=$($x[$_])" }) -join ' '
        Add-Info "3c.bh.skypic.$($x['case'])" $kvs
    }
    # (0.100.2: 3c.bh.skyfull, the Film look's hole at 2560 x 1369, is gone with the look)
    # the shadow's edge and the bent sky at three distances (PLBHCMP)
    $r = Invoke-App 'bh_precision' (Merge $GL @{ PL_BH_COMPARE = '1' }) 3 840
    foreach ($d in (Get-Rows $r.Out 'PLBHCMP')) {
        Add-Check "3c.bh.precision.$($d['dist'])" ((N $d['edgeerr']) -lt 1e-3 -and [int]$d['wrong'] -eq 0 -and (N $d['dir1']) -lt 1e-5 -and (N $d['dir01']) -lt 1e-5) "the shadow's edge $($d['edgeerr']) px, $($d['wrong']) on the wrong side, the bent sky $($d['dir1']) rad, from 0.1 px of the edge $($d['dir01']) rad (limits 1e-3 px, 1e-5 rad)"
    }
    # 3e: the static near the disc's plane, pitch near 90 degrees (check_blackhole.py part_edgeon, the views the owner saw)
    $views = New-Object System.Collections.ArrayList
    [void]$views.Add(@(57.5, 1.575)); [void]$views.Add(@(1000, 1.575)); [void]$views.Add(@(1000, ([math]::PI / 2))); [void]$views.Add(@(57.5, ([math]::PI / 2)))
    foreach ($dd in @(57.5, 1000)) { foreach ($o in @(-0.0035, -0.0018, -0.0007, 0.0007, 0.0018, 0.0035)) { [void]$views.Add(@($dd, ([math]::PI / 2 + $o))) } }
    $spec = ($views | ForEach-Object { [string]::Format($inv, '{0},{1:F7},0.11', $_[0], $_[1]) }) -join ';'
    $r = Invoke-App 'bh_edgeon' (Merge $GL @{ PL_BH_COMPARE = '1'; PL_BH_COMPARE_VIEWS = $spec }) 3 840
    $rows = Get-Rows $r.Out 'PLBHEDGEON'
    Add-Check '3e.edgeon.count' ($rows.Count -eq $views.Count) "the edge-on views were compared ($($rows.Count) of $($views.Count); exit $($r.Code))"
    foreach ($x in $rows) {
        $n = [int]$x['pixels']; $sm = [int]$x['smooth']
        Add-Check "3e.edgeon.$($x['dist'])@$($x['pitch'])" ([int]$x['bad'] -le 0.001 * $n -and [int]$x['badorder'] -le 0.001 * $n -and $sm -gt 100000 -and [int]$x['over8'] -le 0.01 * $sm) "the card = the double lookup ($($x['bad']) of $n differ), the near disc smooth ($($x['over8']) of $sm over 8 levels)"
    }    # 0.95.0: the spinning hole's sky pass alone at the owner's window (GPU timestamps, 9 pictures each), whole and cut after its set-up (1), its radial case
    # (2), its integrals and crossings (3), its whole ray (4), at once (5): the split of REPORT 0.95.0 on this card (blackhole_view.cpp skyTimeHook)
    foreach ($k in 0..5) {
        $e = @{ PL_BH_COMPARE = 'skytime'; PL_BH_SKYTIME = '2560,1369,9' }
        if ($k -gt 0) { $e['PL_BH_SKYSTOP'] = "$k" }
        $r = Invoke-App "bh_skytime$k" (Merge $GL $e) 3 840
        $rows = Get-Rows $r.Out 'PLBHSKYTIME'
        Add-Check "3c.bh.skytime.$k" ($rows.Count -ge 3) "the sky pass timed, cut at $k ($($rows.Count) views; exit $($r.Code))"
        foreach ($x in $rows) { Add-Info "3c.bh.skytime.$k.$($x['case'])" "median $($x['median']) ms, fastest $($x['min']) ms ($($x['w']) x $($x['h']), moving gas $($x['gas']))" }
    }
}

# ---- 3c, 3f: the Orbit Lab's true sunlight, eclipse and the Sun's edge against the CPU twin planet_picture (check_orbit_ui.py review085); 0.94.0: NASA's photo downloaded and drawn ----
if ($Parts -contains 'planets') {
    $tool = Join-Path $Folder 'planet_picture.exe'
    if (-not (Test-Path $tool)) { Add-Check '3c.planets' $false 'planet_picture.exe is not in the folder' }
    else {
        $want = @{ Jupiter = 5; Earth = 2; Neptune = 8 }
        $cases = @(@('Earth', '4.5', @{ PL_TRUELIGHT = '1' }, 'true_Earth'), @('Jupiter', '3.4', @{ PL_TRUELIGHT = '1' }, 'true_Jupiter'), @('Neptune', '3.9', @{ PL_TRUELIGHT = '1' }, 'true_Neptune'),
                   @('Earth', '4.5', @{ PL_DATE = '2024-04-08'; PL_TIME = '18:18'; PL_PAUSED = '1' }, 'eclipse_Earth'))
        foreach ($cs in $cases) {
            $sel, $zoom, $extra, $tag = $cs
            $e = Merge @{ PL_NEWUI = 'on'; PL_SELECT = $sel; PL_ZOOM = $zoom; PL_LOG_PLANET = '1'; PL_LOG_BODYPX = '1'; PL_SKYOFF = '1' } $extra
            $r = Invoke-App "planets_$tag" $e 40 300
            $lines = $r.Out -split "`r?`n"
            $rows = @()
            for ($i = 0; $i -lt $lines.Count - 1; $i++) {
                if ($lines[$i].StartsWith('PLPLANET ') -and $lines[$i + 1].StartsWith('PLPLANETX')) { $rows += , (@($lines[$i] -split '\s+') + @(($lines[$i + 1] -split '\s+') | Select-Object -Skip 1)) }
            }
            $b = $null; if (Test-Path $r.Bmp) { $b = New-Object PlBmp $r.Bmp }
            $mine = @($rows | Select-Object -Skip ([int]($rows.Count * 3 / 4)) | Where-Object { [int]$_[1] -eq $want[$sel] -and $b -and (N $_[2]) -ge 0 -and (N $_[2]) -lt $b.W -and (N $_[3]) -ge 0 -and (N $_[3]) -lt $b.H } | Sort-Object { N $_[4] })
            if (-not $mine.Count -or -not $b) { Add-Check "3c.planets.$tag" $false "the app logged its ball and saved the picture ($($rows.Count) PLPLANET lines)"; continue }
            $f = @($mine[-1] | Select-Object -Skip 1)
            $bin = Join-Path $res "planet_cpu_$tag.bin"
            $p = Invoke-Tool $tool (@($bin) + $f) "planet_cpu_$tag" @{} 300 $res
            if ($p.Code -ne 0) { Add-Check "3c.planets.$tag" $false "planet_picture ran ($($p.Err.Trim()))"; continue }
            $c = [PlBmp]::CompareCpu($bin, $r.Bmp)
            Add-Check "3c.planets.$tag" ($c[0] -gt 5000 -and $c[1] -le 0.01 * $c[0]) "GPU against CPU: $($c[1]) of $($c[0]) pixels over 8 levels (at most 1 %; largest $($c[2])); radius $($f[3]) px"
        }
        $r = Invoke-App 'planets_sun' @{ PL_NEWUI = 'on'; PL_SELECT = 'Sun'; PL_ZOOM = '2.6'; PL_LOG_PLANET = '1'; PL_SKYOFF = '1'; PL_DATE = '2024-05-10'; PL_TIME = '00:00'; PL_PAUSED = '1'; PL_SUNPHOTO_OFFLINE = '1'; PL_SUNPHOTO_CACHE = (Join-Path $res 'sun_photos_empty') } 40 300
        $suns = @($r.Out -split "`r?`n" | Where-Object { $_.StartsWith('PLSUN ') })
        if ($suns.Count -and (Test-Path $r.Bmp)) {
            $f = @(($suns[-1] -split '\s+') | Select-Object -Skip 1)
            Add-Check '3f.sun_groups' ([int]$f[12] -eq 7) "the Sun on 10 May 2024: the record's 7 groups drawn ($($f[12]))"
            $bin = Join-Path $res 'planet_cpu_sun.bin'
            $p = Invoke-Tool $tool (@($bin, 'sun') + $f) 'planet_cpu_sun' @{} 300 $res
            if ($p.Code -eq 0) {
                $c = [PlBmp]::CompareCpu($bin, $r.Bmp)
                Add-Check '3c.planets.sun' ($c[0] -gt 5000 -and $c[1] -le 0.01 * $c[0]) "the Sun's edge and groups, GPU against CPU: $($c[1]) of $($c[0]) pixels over 8 levels (largest $($c[2]))"
            } else { Add-Check '3c.planets.sun' $false "planet_picture ran ($($p.Err.Trim()))" }
        } else { Add-Check '3c.planets.sun' $false "the app logged the Sun ($($suns.Count) PLSUN lines)" }
        # 0.94.0: NASA SDO/HMI's photo of 10 May 2024 downloaded (WinHTTP, on its worker) into a fresh cache, then the Sun with it: GPU (the Radeon) against CPU.
        # 4000 frames: the download (about 1.3 MB) and the picture's decoding finish within them; the check says when not
        $pc = Join-Path $res 'sun_photos'
        if (Test-Path $pc) { Remove-Item -Recurse -Force $pc }
        $r = Invoke-App 'planets_sunphoto' @{ PL_NEWUI = 'on'; PL_SELECT = 'Sun'; PL_ZOOM = '2.6'; PL_LOG_PLANET = '1'; PL_SKYOFF = '1'; PL_DATE = '2024-05-10'; PL_TIME = '00:00'; PL_PAUSED = '1'; PL_SUNPHOTO_CACHE = $pc } 4000 300
        $got = Test-Path (Join-Path $pc '2024-05-10.png')
        Add-Check '3f.sun_photo_download' $got "the photo of 10 May 2024 downloaded and saved ($(if ($got) { [math]::Round((Get-Item (Join-Path $pc '2024-05-10.png')).Length / 1MB, 2) } else { 0 }) MB)"
        $suns = @($r.Out -split "`r?`n" | Where-Object { $_.StartsWith('PLSUN ') })
        if ($suns.Count -and (Test-Path $r.Bmp)) {
            $f = @(($suns[-1] -split '\s+') | Select-Object -Skip 1)
            $n = [int]$f[12]
            $on = $f[13 + 6 * $n + 5]
            Add-Check '3f.sun_photo_shown' ($on -eq '1') "the last frame drew the photo ($on)"
            $bin = Join-Path $res 'planet_cpu_sunphoto.bin'
            $p = Invoke-Tool $tool (@($bin, 'sun') + $f) 'planet_cpu_sunphoto' @{} 300 $res
            if ($p.Code -eq 0) {
                $c = [PlBmp]::CompareCpu($bin, $r.Bmp)
                Add-Check '3c.planets.sunphoto' ($c[0] -gt 5000 -and $c[1] -le 0.01 * $c[0]) "the Sun with NASA's photo, GPU against CPU: $($c[1]) of $($c[0]) pixels over 8 levels (largest $($c[2]))"
            } else { Add-Check '3c.planets.sunphoto' $false "planet_picture ran ($($p.Err.Trim()))" }
        } else { Add-Check '3f.sun_photo_shown' $false "the app logged the Sun ($($suns.Count) PLSUN lines)" }
    }
}

# ---- 3d: the full benchmark, one run, at the owner's window (no PL_WINDOW: the app's own size) ----
# 0.124.0: the app writes the .txt, then the .json (to a temporary name, renamed when whole). The run is stopped once the .json is there, and the
# checks read the .json (ConvertFrom-Json), not the English text.
function Read-BenchJson($hd) {
    $jf = Get-ChildItem $hd -Filter 'physics-lab-benchmark-*.json' -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $jf) { return $null }
    $j = Get-Content $jf.FullName -Raw -Encoding UTF8 | ConvertFrom-Json
    $j | Add-Member -NotePropertyName FilePath -NotePropertyValue $jf.FullName
    return $j
}
function Get-Fps([double]$ms) { if ($ms -gt 0) { return 1000.0 / $ms } else { return 0.0 } }
function Compare-Bench($before, $after) {   # the app's Compare rules: + is better; 3 % worse WARN, 10 % worse REGRESS
    $rows = @()
    $prev = @{}; foreach ($s in $before.scenes) { $prev["$($s.id)#$($s.repeat)"] = $s }
    foreach ($s in $after.scenes) {
        $p = $prev["$($s.id)#$($s.repeat)"]; if (-not $p) { continue }
        $label = $(if ([int]$s.repeat -gt 0) { "$($s.id) (repeat $([int]$s.repeat + 1))" } else { $s.id })
        $rows += ,@('scene', $label, 'p50_fps', (Get-Fps $p.frames.p50_ms), (Get-Fps $s.frames.p50_ms), $true)
        $rows += ,@('scene', $label, 'low1_fps', [double]$p.frames.low1_fps, [double]$s.frames.low1_fps, $true)
        foreach ($k in @('compute', 'picture', 'copy_ui', 'total', 'bh_sky', 'bh_glare')) {
            $gp = $p.gpu_passes.$k; $gs = $s.gpu_passes.$k
            if ($gp -and $gs -and [int]$gp.samples -gt 0 -and [int]$gs.samples -gt 0) { $rows += ,@('pass', $label, $k, [double]$gp.p50_ms, [double]$gs.p50_ms, $false) }
        }
    }
    $pw = @{}; foreach ($w in $before.waits) { $pw[$w.id] = $w }
    foreach ($w in $after.waits) { $p = $pw[$w.id]; if ($p) { $rows += ,@('wait', $w.id, 'middle_ms', [double]$p.middle_ms, [double]$w.middle_ms, $false) } }
    $out = @()
    foreach ($r in $rows) {
        $b = $r[3]; $a = $r[4]
        if ($b -le 0 -or $a -lt 0) { continue }
        $pct = $(if ($r[5]) { 100.0 * ($a - $b) / $b } else { 100.0 * ($b - $a) / $b })
        $v = $(if ($pct -le -10.0) { 'REGRESS' } elseif ($pct -le -3.0) { 'WARN' } else { 'PASS' })
        $out += [pscustomobject]@{ Kind = $r[0]; Id = $r[1]; Metric = $r[2]; Before = $b; After = $a; Pct = $pct; Verdict = $v }
    }
    return $out
}
if ($Parts -contains 'bench') {
    $hd = Join-Path $res 'home_bench'
    if (Test-Path $hd) { Remove-Item -Recurse -Force $hd }
    New-Item -ItemType Directory -Force $hd | Out-Null
    # the owner's window: maximised (2560 x 1369 inside the taskbar), as his own settings keep it
    Set-Content -Path (Join-Path $hd 'settings.txt') -Value $(if ($WindowAt) { "window=2560,1369,$WindowAt,1" } else { 'window=2560,1369,-,-,1' }) -Encoding ASCII
    $r = Invoke-Tool $app @() 'bench' @{ PL_BENCH = 'start'; PL_BENCH_PROFILE = $BenchProfile; PL_SETTINGS = (Join-Path $hd 'settings.txt'); PL_SHOT_DIR = $hd; PL_EXIT_AFTER_SECONDS = '1140' } 1200 $hd 'physics-lab-benchmark-*.json'
    $file = Get-ChildItem $hd -Filter 'physics-lab-benchmark-*.txt' -ErrorAction SilentlyContinue | Select-Object -First 1
    $j = Read-BenchJson $hd
    Add-Check '3d.bench' ($null -ne $file -and $null -ne $j -and [int]$j.schema -eq 2) "the benchmark ran and saved its .txt and .json, schema 2 ($(if ($file) { $file.Name } else { 'no file' }); $([math]::Round($r.Seconds)) s)"
    if ($file -and $j) {
        $ver = $j.env.version
        Copy-Item $file.FullName (Join-Path $res "bench_$ver.txt") -Force
        Copy-Item $j.FilePath (Join-Path $res "bench_$ver.json") -Force
        Add-Info '3d.bench' "profile $($j.env.profile), $($j.scenes.Count) scenes, $($j.waits.Count) waits, $($j.idle.Count) rests; display $($j.env.refresh_hz) Hz; GPU timer reliable: $($j.env.gpu_reliable) ($($j.env.gpu_check)); device memory budget: $($j.env.vram_budget_mb)"
        foreach ($s in $j.scenes) {
            $reach = $(if ([int]$s.reaches -gt 0) { 'reaches' } elseif ([int]$s.reaches -eq 0) { 'BELOW the rate' } else { 'rate not known' })
            Add-Info '3d.bench' ("{0}: p50 {1:N1} fps, 1 % low {2:N1} fps, 0.1 % low {3:N1} fps, GPU total p50 {4:N2} ms, {5}, {6}, OS spikes {7}" -f $s.id, (Get-Fps $s.frames.p50_ms), [double]$s.frames.low1_fps, [double]$s.frames.low01_fps, [double]$s.gpu_passes.total.p50_ms, $s.bottleneck, $reach, $s.os_external_spikes)
        }
        foreach ($w in $j.waits) { Add-Info '3d.bench' ("{0}: middle {1:N0} ms, worst {2:N0} ms{3}" -f $w.id, [double]$w.middle_ms, [double]$w.worst_ms, $(if ([int]$w.capped -gt 0) { ', CAPPED' } else { '' })) }
        foreach ($i in $j.idle) { Add-Check "3d.bench.$($i.id)" ($i.verdict -eq 'quiet') ("at rest: {0} (processor {1:P1} of the whole, redraws {2}, worker busy {3})" -f $i.verdict, [double]$i.cpu_share, $i.redraws, $i.worker_busy) }
        if ($Baseline) {
            if (-not (Test-Path $Baseline)) { Add-Check '3d.bench.compare' $false "the baseline $Baseline is not there" }
            else {
                $base = Get-Content $Baseline -Raw -Encoding UTF8 | ConvertFrom-Json
                if ([int]$base.schema -ne 2) { Add-Check '3d.bench.compare' $false "the baseline $Baseline is not a schema 2 result" }
                else {
                    $d = @(Compare-Bench $base $j)
                    $lines = $d | ForEach-Object { "{0,-5} {1,-40} {2,-9} {3,10:N2} {4,10:N2} {5,7:+0.0;-0.0}%  {6}" -f $_.Kind, $_.Id, $_.Metric, $_.Before, $_.After, $_.Pct, $_.Verdict }
                    Set-Content -Path (Join-Path $res 'bench-compare.txt') -Value (@("before: $Baseline ($($base.env.version))", "after:  $($j.FilePath) ($ver)") + $lines) -Encoding UTF8
                    $reg = @($d | Where-Object { $_.Verdict -eq 'REGRESS' }); $warn = @($d | Where-Object { $_.Verdict -eq 'WARN' })
                    foreach ($x in $reg) { Add-Info '3d.bench.compare' ("REGRESS {0} {1}: {2:N2} -> {3:N2} ({4:+0.0;-0.0} %)" -f $x.Id, $x.Metric, $x.Before, $x.After, $x.Pct) }
                    Add-Info '3d.bench.compare' "against $($base.env.version): $($d.Count) values, $($warn.Count) WARN, $($reg.Count) REGRESS (results\bench-compare.txt)"
                }
            }
        }
    }
}

# ---- 3e: the open items that need the owner's hardware, each in a short benchmark run of its own ----
function Invoke-BenchOnly([string]$name, [string]$only, [hashtable]$more) {
    $hd = Join-Path $res "home_$name"
    if (Test-Path $hd) { Remove-Item -Recurse -Force $hd }
    New-Item -ItemType Directory -Force $hd | Out-Null
    Set-Content -Path (Join-Path $hd 'settings.txt') -Value $(if ($WindowAt) { "window=2560,1369,$WindowAt,1" } else { 'window=2560,1369,-,-,1' }) -Encoding ASCII
    $e = @{ PL_BENCH = 'start'; PL_BENCH_ONLY = $only; PL_SETTINGS = (Join-Path $hd 'settings.txt'); PL_SHOT_DIR = $hd; PL_EXIT_AFTER_SECONDS = '600' }
    if ($more) { foreach ($k in $more.Keys) { $e[$k] = $more[$k] } }
    $r = Invoke-Tool $app @() $name $e 660 $hd 'physics-lab-benchmark-*.json'
    $r | Add-Member Json (Read-BenchJson $hd)
    $r | Add-Member Log (Join-Path $hd 'gpu-paths-log.txt')
    return $r
}
if ($Parts -contains 'items') {
    # idle.orbit_paused: the Orbit Lab at rest keeps its picture (0.75.0: 766 drawings in 3 s). The log names the key's parts that changed.
    $r = Invoke-BenchOnly 'item_rest_orbit' 'idle.orbit_paused' @{}
    $i = $(if ($r.Json) { $r.Json.idle | Where-Object { $_.id -eq 'idle.orbit_paused' } | Select-Object -First 1 } else { $null })
    if ($i -and $i.why) { Add-Info '3e.idle.orbit_paused' "why drawn anew: $($i.why)" }
    $anew = @(); if (Test-Path $r.Log) { $anew = @(Get-Content $r.Log | Where-Object { $_ -match 'drawn anew for' }) }
    if ($anew.Count) { Add-Info '3e.idle.orbit_paused' ("the log: " + ($anew[0] -replace '^\[vulkan\] \[\w+\] \[\s*[\d.]+ ms\]\s*', '')) }
    Add-Check '3e.idle.orbit_paused' ($i -and $i.verdict -eq 'quiet' -and [int]$i.redraws -eq 0) "the Orbit Lab at rest keeps its picture ($(if ($i) { "$($i.verdict), $($i.redraws) redraws" } else { 'no result' }))"
    # the Black Hole Lab at rest: still (no redraw allowed) and with the moving gas (redraws by design; the processor and the worker count)
    foreach ($id in @('idle.bh_static_spin', 'idle.bh_live_gas_budget')) {
        $r = Invoke-BenchOnly "item_$id" $id @{}
        $i = $(if ($r.Json) { $r.Json.idle | Where-Object { $_.id -eq $id } | Select-Object -First 1 } else { $null })
        Add-Check "3e.$id" ($i -and $i.verdict -eq 'quiet') $(if ($i) { "{0} (processor {1:P1} of the whole, redraws {2}, worker busy {3}, animated {4})" -f $i.verdict, [double]$i.cpu_share, $i.redraws, $i.worker_busy, $i.animated } else { 'no result' })
    }
    # ui.window_resize_kerr from a maximised window (the scene restores it first and maximises it after)
    $r = Invoke-BenchOnly 'item_resize_max' 'ui.window_resize_kerr' @{}
    $s = $(if ($r.Json) { $r.Json.scenes | Where-Object { $_.id -eq 'ui.window_resize_kerr' } | Select-Object -First 1 } else { $null })
    if ($s) { Add-Info '3e.resize.maximised' $s.line; foreach ($n in $s.notes) { Add-Info '3e.resize.maximised' $n } }
    $saved = Get-Content (Join-Path $res 'home_item_resize_max\settings.txt') -ErrorAction SilentlyContinue | Where-Object { $_ -like 'window=*' }
    Add-Check '3e.resize.maximised' ($s -and $saved -match ',1$') "the scene ran from a maximised window and left it maximised (settings: $saved)"
    if ($NoKeys) { Add-Info '3e.fullscreen' 'skipped (-NoKeys)' } else {
    # full screen: F11 pressed twice through Windows (the app's own key) over the Black Hole Lab, at the screen's own size
    $hd = Join-Path $res 'home_item_fullscreen'
    if (Test-Path $hd) { Remove-Item -Recurse -Force $hd }
    New-Item -ItemType Directory -Force $hd | Out-Null
    $keys = Start-Job -ScriptBlock {
        $sh = New-Object -ComObject WScript.Shell
        foreach ($t in 6, 7) { Start-Sleep $t; [void]$sh.AppActivate('Physics Lab'); Start-Sleep -Milliseconds 300; $sh.SendKeys('{F11}') }
    }
    $r = Invoke-Tool $app @() 'item_fullscreen' @{ PL_BLACKHOLE = '1'; PL_SETTINGS = (Join-Path $hd 'settings.txt'); PL_SHOT_DIR = $hd; PL_EXIT_AFTER_SECONDS = '22' } 120 $hd
    Receive-Job $keys -Wait -ErrorAction SilentlyContinue | Out-Null; Remove-Job $keys -Force
    $sw = @(); $log = Join-Path $hd 'gpu-paths-log.txt'
    if (Test-Path $log) { $sw = @(Get-Content $log | Where-Object { $_ -match 'swapchain' } | ForEach-Object { $_ -replace '^\[vulkan\] \[\s*[\d.]+ ms\]\s*', '' }) }
    $scr = Get-CimInstance Win32_VideoController | Where-Object { $_.CurrentHorizontalResolution } | Select-Object -First 1
    $full = "$($scr.CurrentHorizontalResolution) x $($scr.CurrentVerticalResolution)"
    Add-Check '3e.fullscreen' ($r.Code -eq 0 -and ($sw -match [regex]::Escape($full))) "F11 twice over the Black Hole Lab: exit $($r.Code), a swapchain at the screen's $full ($(@($sw | Select-Object -Unique) -join ' | '))"
    }
}

# ---- 3b: gpu-paths-log.txt, every [vulkan] line; a path that fell back to the CPU is a finding ----
if ($Parts -contains 'logs') {
    $logs = @(Get-ChildItem $res -Recurse -Filter 'gpu-paths-log.txt' -ErrorAction SilentlyContinue)
    $own = Join-Path $env:APPDATA 'PhysicsLab\PhysicsLab\gpu-paths-log.txt'
    if (Test-Path $own) { $logs += Get-Item $own }   # (read only: the owner's own log from his last use of the app)
    # every [vulkan] line of every log goes to results\logs-vulkan.txt; the summary lists the lines that say a path is off, died or draws anew
    $all = Join-Path $res 'logs-vulkan.txt'
    Set-Content -Path $all -Value '' -Encoding UTF8
    $seen = @{}
    foreach ($l in $logs) {
        $name = $(if ($l.FullName -eq $own) { "the owner's own log ($own)" } else { $l.Directory.Name })
        $lines = @(Get-Content $l.FullName | Where-Object { $_ -match '^\[vulkan\]' })
        $swap = @($lines | Where-Object { $_ -match 'swapchain made again' }).Count
        Add-Content -Path $all -Value "==== $name ($($lines.Count) [vulkan] lines, $swap of them 'swapchain made again')" -Encoding UTF8
        Add-Content -Path $all -Value ($lines | Where-Object { $_ -notmatch 'swapchain made again' }) -Encoding UTF8
        Add-Info 'logs.vulkan' "$name : $($lines.Count) [vulkan] lines ($swap swapchain rebuilds)"
        foreach ($ln in $lines) {
            $t = ($ln -replace '\[\s*[\d.]+ ms\]\s*', '')   # (the time stamp off: the same line from several runs is listed once)
            $bad = $t -match '(?i)switched off|is off|turned off|died|fell back|not made|could not|crash|drawn anew' -and $t -notmatch '(?i)passed|succeeded'
            if ($bad -and -not $seen.ContainsKey($t)) { $seen[$t] = $name; Add-Check 'logs.vulkan' $false "$t   [$name]" }
        }
    }
    if (-not $logs.Count) { Add-Info 'logs.vulkan' 'no gpu-paths-log.txt found' }
}

# ---- 3g: the Vulkan validation layers, if installed ----
if ($Parts -contains 'validation') {
    $have = $false
    foreach ($key in @('HKLM:\SOFTWARE\Khronos\Vulkan\ExplicitLayers', 'HKCU:\SOFTWARE\Khronos\Vulkan\ExplicitLayers')) {
        $it = Get-Item $key -ErrorAction SilentlyContinue
        if ($it) { foreach ($n in $it.Property) { if ($n -match 'VkLayer_khronos_validation') { $have = $true } } }
    }
    if (-not $have) { Add-Info '3g.validation' 'the Khronos validation layers are not installed: skipped' }
    else {
        # 0.111.0: the Vulkan loader's own notes on layers other programs installed (OBS, AMD's switchable graphics) come the same way: not about the app's calls
        $otherLayers = '^PLVKVALIDATION warning: (Removing layer|Layer) VK_LAYER_(?!KHRONOS)\w+ .*(because it is a duplicate of|uses API version)'
        foreach ($lab in $labs.Keys) {
            $r = Invoke-App "validation_$lab" (Merge $labs[$lab] @{ PL_VK_VALIDATION = '1' }) 30 300
            $all = @($r.Err -split "`r?`n" | Where-Object { $_.StartsWith('PLVKVALIDATION') })
            $msgs = @($all | Where-Object { $_ -notmatch $otherLayers })
            Add-Check "3g.validation.$lab" ($msgs.Count -eq 0 -and $r.Out -match "PLVK validation errors=0 warnings=$($all.Count)\b") "no validation message ($($msgs.Count); first: $($msgs | Select-Object -First 1))"
        }
        # 0.111.0: the same while the Black Hole Lab's window changes size all the time. The images keep their memory, so it is asked for only as the window
        # grows past its largest size yet: less than one image a size (before: six or more images at every size)
        $r = Invoke-BenchOnly 'validation_resize' 'ui.window_resize_kerr' @{ PL_VK_VALIDATION = '1' }
        $msgs = @($r.Err -split "`r?`n" | Where-Object { $_.StartsWith('PLVKVALIDATION') -and $_ -notmatch $otherLayers })
        Add-Check '3g.validation.resize' ($r.Json -and $msgs.Count -eq 0) "no validation message while the window is resized ($($msgs.Count); first: $($msgs | Select-Object -First 1))"
        # 0.124.0: also the benchmark's own Vulkan work (timestamp copies at the top of later frames, the timer's check) under the layers
        $r2 = Invoke-BenchOnly 'validation_bench' 'bh.kerr_spin_orbit,collider.tau_field_rich,wait.switch_bh_to_collider,idle.collider_still' @{ PL_VK_VALIDATION = '1'; PL_BENCH_WARMUP = '0.5'; PL_BENCH_MEASURE = '1' }
        $m2 = @($r2.Err -split "`r?`n" | Where-Object { $_.StartsWith('PLVKVALIDATION') -and $_ -notmatch $otherLayers })
        Add-Check '3g.validation.bench' ($r2.Json -and $m2.Count -eq 0) "no validation message in a short benchmark run ($($m2.Count); first: $($m2 | Select-Object -First 1))"
        $s = $(if ($r.Json) { $r.Json.scenes | Where-Object { $_.id -eq 'ui.window_resize_kerr' } | Select-Object -First 1 } else { $null })
        $note = $(if ($s) { @($s.notes) -join "`n" } else { '' })
        $mem = [regex]::Match($note, 'New picture memory \(1 MB or more\) asked for while counted: (\d+) times')
        $sz = $(if ($s) { [int]$s.swapchains } else { 0 })
        Add-Check '3g.resize.memory' ($mem.Success -and $sz -gt 0 -and [int]$mem.Groups[1].Value -lt $sz) "image memory is kept while the window is resized ($($mem.Groups[1].Value) allocations of 1 MB or more in $sz new sizes)"
    }
}

Write-Line "DONE  $script:nPass passed, $script:nFail failed"
