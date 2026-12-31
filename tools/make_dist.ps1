# Builds the playable release: the game files from the original CD plus our WING32.dll, settings and readme.
# Usage: pwsh -File tools/make_dist.ps1 [-Iso "path\to\disc.iso"]
# Writes dist\Gordi\ and dist\Gordi-Revived.zip. Needs Python 3, 7-Zip and Visual Studio 2022 (C++).
param([string]$Iso = "")
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$dist = Join-Path $root "dist"
$game = Join-Path $dist "Gordi"
$zip = Join-Path $dist "Gordi-Revived.zip"
$sevenZip = "$env:ProgramFiles\7-Zip\7z.exe"
if (-not (Test-Path $sevenZip)) { throw "7-Zip not found: $sevenZip" }

Remove-Item $dist -Recurse -Force -ErrorAction SilentlyContinue
$isoArgs = @()
if ($Iso) { $isoArgs += "--src", $Iso }
python (Join-Path $root "tools\build.py") @isoArgs --out $game
if ($LASTEXITCODE) { throw "tools\build.py failed" }
& (Join-Path $root "build.bat")
if ($LASTEXITCODE) { throw "build failed" }
Copy-Item (Join-Path $root "wrapper\build\out\Release\WING32.dll"), (Join-Path $root "wrapper\GordiRevived.ini"),
    (Join-Path $root "docs\README-Revived.txt") $game

# everything the game needs must be there (the game's own files are checked by build.py)
$needed = @("Math.exe", "math.ini", "MATH1E.A", "MATH1E.B", "MATH1E.C", "MATH1E.DAT", "FINALE.AVI", "MAZE.INI", "TETRIS.INI",
    "SHAPES.INI", "DELETE.INI", "sound.ini", "Manual.rtf", "WING32.dll", "GordiRevived.ini", "README-Revived.txt")
foreach ($f in $needed) { if (-not (Test-Path (Join-Path $game $f))) { throw "missing in the release: $f" } }

& $sevenZip a -tzip -mx=7 -mmt=8 $zip $game | Out-Null
if ($LASTEXITCODE) { throw "zip failed" }
Write-Output "$zip ($([math]::Round((Get-Item $zip).Length / 1MB)) MB)"
Write-Output "SHA-256 $((Get-FileHash $zip -Algorithm SHA256).Hash.ToLower())"
