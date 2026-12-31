# Background test run of game\Math.exe: on a hidden desktop (or, with -Default, on the user's one but cloaked, past the
# monitors and never activated), in a job that may not change the display settings (tools/deskrun.c); no sound, the
# real mouse and keyboard unused (wrapper/src/test.c). The picture shown is saved every -Frames seconds in
# scratch\frames, a contact sheet in scratch\sheet.png. Prints the port's log and what the game wrote in its folder.
# Usage: pwsh -File tools/run_test.ps1 [-Seconds 60] [-Frames 3] [-Events "10:key:esc 15:at:400,300"] [-Level 2]
#        [-Set "display.renderer=gdi"] [-Grep regex] [-GameArgs "..."] [-GameDir dist\x] [-Fresh] [-Default] [-Shots 20]
# -Fresh: the player's data (Math1.all) and math.ini set aside for the run and put back afterwards.
# -Events: see wrapper/src/test.c. -Set: "section.key=value ..." in GordiRevived.ini for this run only.
# -Shots 20: every 20 s the game's windows are listed and pictured (deskrun) into scratch\shots.
param([int]$Seconds = 60, [double]$Frames = 3, [string]$Events = "", [int]$Level = 2, [string]$Set = "",
      [string]$Grep = "", [string]$GameArgs = "", [string]$GameDir = "", [switch]$Fresh, [switch]$Default,
      [double]$Shots = 0)
$root = Split-Path -Parent $PSScriptRoot
$game = if ($GameDir) { (Resolve-Path $GameDir).Path } else { Join-Path $root "game" }
$exe = Join-Path $game "Math.exe"
$ini = Join-Path $game "GordiRevived.ini"
$log = Join-Path $game "GordiRevived.log"
$frameDir = Join-Path $root "scratch\frames"
if (Get-Process Math -ErrorAction SilentlyContinue) { "Math.exe is already running: one at a time, not starting"; exit 1 }

Add-Type -Namespace W -Name M -MemberDefinition @'
[DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
[DllImport("kernel32.dll")] public static extern bool WritePrivateProfileString(string s, string k, string v, string f);
'@
$before = @{}
Get-ChildItem $game -File | ForEach-Object { $before[$_.Name] = "$($_.Length) $($_.LastWriteTime.Ticks)" }
$aside = Join-Path $root "scratch\aside"
if (Test-Path $aside) { throw "$aside exists: an earlier run did not put the player's files back" }
New-Item -ItemType Directory $aside | Out-Null
Copy-Item $ini $aside
if ($Fresh) { foreach ($n in "Math1.all", "math.ini") { if (Test-Path "$game\$n") { Copy-Item "$game\$n" $aside } }; Remove-Item "$game\Math1.all" -ErrorAction SilentlyContinue }
foreach ($kv in ($Set -split " " | Where-Object { $_ })) {
    $k, $v = $kv -split "=", 2
    $sec, $key = $k -split "\.", 2
    [W.M]::WritePrivateProfileString($sec, $key, $v, $ini) | Out-Null
}

$env:GORDI_TEST_BACKGROUND = "1"
$env:GORDI_TEST_MUTE = "1"
$env:GORDI_INPUT = $Events
$env:GORDI_LOG_LEVEL = $Level
$env:GORDI_FRAMES = $Frames.ToString([cultureinfo]::InvariantCulture)
$env:GORDI_FRAMES_DIR = $frameDir
$env:GORDI_WATCHDOG = "1"
Remove-Item $frameDir -Recurse -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $frameDir | Out-Null
Remove-Item $log -ErrorAction SilentlyContinue

$deskrun = Join-Path $root "scratch\deskrun.exe"
if (!(Test-Path $deskrun) -or (Get-Item $deskrun).LastWriteTime -lt (Get-Item "$PSScriptRoot\deskrun.c").LastWriteTime) {
    $vc = "$env:ProgramFiles\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat"
    cmd /c "call `"$vc`" >nul && cl /nologo /O1 /Fe:`"$deskrun`" /Fo:`"$root\scratch\deskrun.obj`" `"$PSScriptRoot\deskrun.c`" user32.lib gdi32.lib advapi32.lib shlwapi.lib" | Out-Host
    Remove-Item "$root\scratch\deskrun.obj" -ErrorAction SilentlyContinue
    if (!(Test-Path $deskrun)) { throw "deskrun.exe not built" }
}
$env:DESKRUN_DESKTOP = if ($Default) { "default" } else { "" }
$env:DESKRUN_MEDIUM = "1"
$shotDir = Join-Path $root "scratch\shots"
Remove-Item $shotDir -Recurse -ErrorAction SilentlyContinue
$t0 = Get-Date
$screen = "$([W.M]::GetSystemMetrics(0))x$([W.M]::GetSystemMetrics(1))"
$psi = [System.Diagnostics.ProcessStartInfo]::new($deskrun, "$Seconds $($Shots.ToString([cultureinfo]::InvariantCulture)) `"$shotDir`" `"$exe`" $GameArgs")
$psi.WorkingDirectory = $game
$psi.UseShellExecute = $false
$p = [System.Diagnostics.Process]::Start($psi)
$cpu = 0
while (!$p.WaitForExit(200)) {
    $m = Get-Process Math -ErrorAction SilentlyContinue
    if ($m) { $cpu = $m.TotalProcessorTime.TotalSeconds; $wall = ((Get-Date) - $m.StartTime).TotalSeconds }
    $now = "$([W.M]::GetSystemMetrics(0))x$([W.M]::GetSystemMetrics(1))"
    if ($now -ne $screen) { Stop-Process -Id $p.Id -Force; "RESOLUTION CHANGED from $screen to ${now}: game closed"; break }
    if (((Get-Date) - $t0).TotalSeconds -gt $Seconds + 15) { Stop-Process -Id $p.Id -Force; "deskrun did not end: closed"; break }
}
Start-Sleep 1
"exit code $($p.ExitCode); processor $([math]::Round($cpu, 1)) s of $([math]::Round($wall, 1)) s"
"---- files written in the game folder"
Get-ChildItem $game -File | Where-Object { $before[$_.Name] -ne "$($_.Length) $($_.LastWriteTime.Ticks)" -and $_.Name -notin "GordiRevived.log", "GordiRevived.ini" } | ForEach-Object { "$($_.Name) $($_.Length)" }
if ($Fresh) { Remove-Item "$game\Math1.all" -ErrorAction SilentlyContinue }
Get-ChildItem $aside -File | ForEach-Object { Move-Item $_.FullName $game -Force }
Remove-Item $aside
Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000; StartTime = $t0 } -ErrorAction SilentlyContinue |
    Where-Object { $_.Message -match 'Math.exe' } | ForEach-Object { "CRASH: " + (($_.Message -split "`n")[0..6] -join " | ") }
python (Join-Path $PSScriptRoot "sheet.py") (Join-Path $root "scratch\sheet.png") 5 $frameDir 2>$null
if (Test-Path $log) {
    "---- GordiRevived.log"
    $lines = Get-Content $log
    if ($Grep) { $lines = $lines | Select-String $Grep }
    $lines | Select-Object -First 120
}
