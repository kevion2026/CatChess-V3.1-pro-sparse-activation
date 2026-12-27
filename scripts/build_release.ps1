# Build CatChess V3.1-pro from this standalone source tree.
# Usage: powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build_release.ps1 [-Gxx <path-to-g++.exe>]
[CmdletBinding()]
param(
    [string]$Gxx = "",
    [string]$OutputDir = ""
)
$ErrorActionPreference = "Stop"
$scriptsDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = Split-Path -Parent $scriptsDir
if (-not $Gxx) {
    $cmd = Get-Command g++.exe -ErrorAction SilentlyContinue
    if ($cmd) { $Gxx = $cmd.Source } else {
        $geoDir = Get-ChildItem -LiteralPath (Split-Path -Parent $repoRoot) -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -like "GeoLite*" } | Select-Object -First 1
        if ($geoDir) { $Gxx = Join-Path $geoDir.FullName "tools\w64devkit\w64devkit\bin\g++.exe" }
    }
}
if (-not $Gxx -or -not (Test-Path -LiteralPath $Gxx)) { throw "g++.exe not found. Pass -Gxx <path-to-g++.exe> (requires AVX-512 support for -march=native profile)." }
$tmpDir = Join-Path $repoRoot ".gotmp"
New-Item -ItemType Directory -Force -Path $tmpDir | Out-Null
$env:TMP = $tmpDir
$env:TEMP = $tmpDir
if (-not $OutputDir) { $OutputDir = Join-Path $repoRoot "build\release" }
& (Join-Path $scriptsDir "build_engine.ps1") -Name "CatChess-V3.1-pro-local" -BuildId "CatChess-V3.1-pro" -ExtraDefines "V31_VOTE_FIX2,V31_PLAN_ROOT_REORDER" -OutputDir $OutputDir -Gxx $Gxx
