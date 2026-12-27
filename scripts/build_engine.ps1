# Unified, traceable C++ engine builder (replaces ad-hoc flag copies and broken Omit logic).
# - Atomic output via private GUID temp dir (no shared .rsp races, no half-written exes)
# - Strict OmitDefines validation (by macro name, ignoring =value; unmatched omit -> error)
# - Unknown ExtraDefines macro detection (catches unimplemented/typo macros before compiling)
# - No warning suppression; macro redefinitions fail loudly via compiler output check
# - Automatic UTF-8 (no BOM) manifest with source/weights/defines/binary hashes
# - UCI id name carries ENGINE_BUILD_ID unless -NoBuildId is passed
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Name,
    [object[]]$ExtraDefines = @(),
    [object[]]$OmitDefines = @(),
    [switch]$LegacyRootOrder,
    [switch]$NoPlan,
    [switch]$NoBuildId,
    [string]$BuildId = "",
    [switch]$AllowUnknownDefines,
    [switch]$AllowReleaseWrite,
    [string]$WeightsHeader = "sparse_tree_v3pro32x460_weights.h",
    [string]$Source = "v5_shared.cpp",
    [string]$OutputDir = "",
    [string]$BaselineExe = "",
    [switch]$StrictHashCheck,
    [string]$Gxx = ""
)

$ErrorActionPreference = "Stop"
$scriptsDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$goRoot = Split-Path -Parent $scriptsDir
$projRoot = Split-Path -Parent $goRoot
$cppDir = Join-Path $goRoot "cpp"

. (Join-Path $scriptsDir "engine_flags.ps1")

if ($Name -notmatch '^[A-Za-z0-9_.-]+$') { throw "Name must be ASCII letters/digits/._- (got '$Name')" }
if (-not $OutputDir) { $OutputDir = Join-Path $goRoot "build\$Name" }
if (-not [IO.Path]::IsPathRooted($OutputDir)) { $OutputDir = Join-Path $goRoot $OutputDir }
$outDirFull = [IO.Path]::GetFullPath($OutputDir)
$leafName = Split-Path -Leaf $outDirFull
if (-not $AllowReleaseWrite -and ($leafName -like '*-release' -or $outDirFull -match 'CatChess-V3-pro-release$')) {
    throw "Refusing to write into a release root directory ($outDirFull). Pass -AllowReleaseWrite only for deliberate releases."
}
New-Item -ItemType Directory -Force -Path $outDirFull | Out-Null

if (-not $Gxx) {
    $geoDir = Get-ChildItem -LiteralPath $projRoot -Directory | Where-Object { $_.Name -like "GeoLite*" } | Select-Object -First 1
    if (-not $geoDir) { throw "GeoLite directory not found under $projRoot" }
    $Gxx = Join-Path $geoDir.FullName "tools\w64devkit\w64devkit\bin\g++.exe"
}
if (-not (Test-Path -LiteralPath $Gxx)) { throw "g++ not found: $Gxx" }

if (-not $WeightsHeader.EndsWith(".h")) { $WeightsHeader = "$WeightsHeader.h" }
if (-not (Test-Path -LiteralPath (Join-Path $cppDir $WeightsHeader))) { throw "Weights header not found in cpp/: $WeightsHeader" }
if (-not (Test-Path -LiteralPath (Join-Path $cppDir $Source))) { throw "Source not found in cpp/: $Source" }

# Validate ExtraDefines macros against engine sources to catch typos / unimplemented switches.
$rawExtraTokens = @(Split-DefineTokens $ExtraDefines)
if (-not $AllowUnknownDefines) {
    $srcFiles = Get-ChildItem -LiteralPath $cppDir -File |
        Where-Object { $_.Extension -in @('.h','.inc','.cpp') -and $_.Length -lt 5MB -and $_.Name -notlike '*_weights.h' }
    $searchText = ($srcFiles | ForEach-Object { [IO.File]::ReadAllText($_.FullName) }) -join "`n"
    foreach ($tok in $rawExtraTokens) {
        $mname = Get-MacroName $tok
        if ($mname -eq 'ENGINE_BUILD_ID') { continue }
        if ($searchText -notmatch ("\b" + [regex]::Escape($mname) + "\b")) {
            throw "ExtraDefines macro '$mname' does not appear anywhere in engine sources. Typo or unimplemented switch? (Pass -AllowUnknownDefines to override)"
        }
    }
}

$flagsHashInput = ($rawExtraTokens -join ',') + '|' + ($OmitDefines -join ',') + '|NoPlan=' + $NoPlan.IsPresent + '|W=' + $WeightsHeader
$sha = [Security.Cryptography.SHA256]::Create()
$flagsHash6 = ([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($flagsHashInput)))).Replace('-','').Substring(0,6)
$buildId = if ($BuildId) { $BuildId } elseif ($NoBuildId) { "" } else { "CatChess-$Name-$flagsHash6" }
if ($buildId -notmatch '^[A-Za-z0-9_.-]+$') { throw "BuildId must be ASCII letters/digits/._- (got '$buildId')" }

$defines = @(Resolve-EngineDefines -ExtraDefines $ExtraDefines -OmitDefines $OmitDefines `
    -NoPlan:$NoPlan -LegacyRootOrder:$LegacyRootOrder -WeightsHeader $WeightsHeader -EngineBuildId $buildId)

$tmpRoot = Join-Path $goRoot ".gotmp"
New-Item -ItemType Directory -Force -Path $tmpRoot | Out-Null
$workDir = Join-Path $tmpRoot ("b_" + $Name + "_" + [Guid]::NewGuid().ToString("N").Substring(0, 10))
New-Item -ItemType Directory -Force -Path $workDir | Out-Null
$env:TMP = $workDir
$env:TEMP = $workDir

# Keep all compile/link temp paths relative from cpp/ so response files are pure ASCII.
$relWork = "../.gotmp/" + (Split-Path -Leaf $workDir)
$objectRel = "$relWork/engine.o"
$exeRel = "$relWork/engine.exe"
$compileRsp = Join-Path $workDir "compile.rsp"
$linkRsp = Join-Path $workDir "link.rsp"

$compileLines = @($defines) + @("-MMD", "-MP", "-c", $Source, "-o", $objectRel)
# Response files strip bare quotes unless escaped; escape all double quotes uniformly here.
$rspLines = $compileLines | ForEach-Object { $_ -replace '"', '\"' }
[IO.File]::WriteAllLines($compileRsp, $rspLines, (New-Object System.Text.UTF8Encoding($false)))
$linkLines = @("-static", "-s", $objectRel, "-o", $exeRel)
[IO.File]::WriteAllLines($linkRsp, $linkLines, (New-Object System.Text.UTF8Encoding($false)))

$compilerVersion = (& $Gxx --version | Select-Object -First 1)
$sw = [Diagnostics.Stopwatch]::StartNew()
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
Push-Location $cppDir
try {
    Write-Host "Compiling $Name -> $outDirFull"
    $ErrorActionPreference = "Continue"  # native stderr notes/warnings must not become terminating NativeCommandError
    $cOut = @(& $Gxx "@$compileRsp" 2>&1 | ForEach-Object { $_.ToString() })
    $compileRc = $LASTEXITCODE
    $ErrorActionPreference = "Stop"
    [IO.File]::WriteAllLines((Join-Path $workDir "compile.log"), [string[]]$cOut, $utf8NoBom)
    if ($cOut.Count -gt 0) { $cOut | Write-Host }
    if ($compileRc -ne 0) { throw "g++ compile failed with exit code $compileRc (work dir: $workDir)" }
    $logText = [IO.File]::ReadAllText((Join-Path $workDir "compile.log"))
    if ($logText -match "warning:.*redefined") { throw "Macro redefinition warning detected despite override logic; check log at $workDir" }

    $ErrorActionPreference = "Continue"
    $lOut = @(& $Gxx "@$linkRsp" 2>&1 | ForEach-Object { $_.ToString() })
    $linkRc = $LASTEXITCODE
    $ErrorActionPreference = "Stop"
    [IO.File]::WriteAllLines((Join-Path $workDir "link.log"), [string[]]$lOut, $utf8NoBom)
    if ($lOut.Count -gt 0) { $lOut | Write-Host }
    if ($linkRc -ne 0) { throw "g++ link failed with exit code $linkRc" }
} finally {
    $ErrorActionPreference = "Stop"
    Pop-Location
}
$sw.Stop()

$builtTmpExe = Join-Path $workDir "engine.exe"
if (-not (Test-Path -LiteralPath $builtTmpExe)) { throw "Linked binary missing at $builtTmpExe" }

$finalExe = Join-Path $outDirFull ($Name + ".exe")
Move-Item -LiteralPath $builtTmpExe -Destination $finalExe -Force
$exeSha = (Get-FileHash -LiteralPath $finalExe -Algorithm SHA256).Hash.ToLowerInvariant()
$exeSize = (Get-Item -LiteralPath $finalExe).Length

# Source hashes for traceability
$sourceHashes = [ordered]@{}
Get-ChildItem -LiteralPath $cppDir -File | Where-Object { $_.Extension -in @('.h','.inc','.cpp','.ps1') } | ForEach-Object {
    $sourceHashes[$_.Name] = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
}
$vendorHashes = [ordered]@{}
Get-ChildItem -LiteralPath (Join-Path $goRoot "vendor\geolite") -File -Filter *.h | ForEach-Object {
    $vendorHashes["vendor/geolite/" + $_.Name] = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
}

$gitCommit = ""; $gitDirty = $null
Push-Location $goRoot
try {
    $gitCommit = (git rev-parse HEAD 2>$null)
    if ($LASTEXITCODE -ne 0) { $gitCommit = "" }
    $st = git status --porcelain 2>$null
    $gitDirty = [bool]($st)
} finally { Pop-Location }

$identicalToBaseline = $false
$baselineSha = ""
if ($BaselineExe -and (Test-Path -LiteralPath $BaselineExe)) {
    $baselineSha = (Get-FileHash -LiteralPath $BaselineExe -Algorithm SHA256).Hash.ToLowerInvariant()
    $identicalToBaseline = ($baselineSha -eq $exeSha)
}

$manifest = [ordered]@{
    schemaVersion = 1
    name = $Name
    uciBuildId = $buildId
    builtAtUtc = (Get-Date).ToUniversalTime().ToString("o")
    outputPath = $finalExe
    binarySha256 = $exeSha
    sizeBytes = $exeSize
    source = $Source
    weightsHeader = $WeightsHeader
    weightsHeaderSha256 = (Get-FileHash -LiteralPath (Join-Path $cppDir $WeightsHeader) -Algorithm SHA256).Hash.ToLowerInvariant()
    definesResolved = $defines
    extraDefines = $rawExtraTokens
    omitDefines = @($OmitDefines)
    noPlan = [bool]$NoPlan
    engineBuildIdMacro = [bool](-not $NoBuildId)
    compilerVersion = $compilerVersion
    gitCommit = $gitCommit
    gitDirty = $gitDirty
    sourceFilesSha256 = $sourceHashes
    vendorHeadersSha256 = $vendorHashes
    baselineExeSha256 = $baselineSha
    identicalToBaseline = $identicalToBaseline
    buildSeconds = [Math]::Round($sw.Elapsed.TotalSeconds, 2)
    workDir = $workDir
}
$manifestPath = $finalExe + ".manifest.json"
$jsonText = $manifest | ConvertTo-Json -Depth 6
[IO.File]::WriteAllText($manifestPath, $jsonText, (New-Object System.Text.UTF8Encoding($false)))

if ($identicalToBaseline -and ($rawExtraTokens.Count -gt 0 -or @($OmitDefines).Count -gt 0 -or $NoPlan)) {
    $msg = "WARNING: $finalExe is byte-identical to baseline ($BaselineExe) despite non-empty Extra/Omit/NoPlan flags! Macro may be dead or not wired."
    Write-Host $msg -ForegroundColor Yellow
    if ($StrictHashCheck) { throw $msg }
}
Write-Host ("Built {0} in {1:N1}s (sha256={2}, manifest={3})" -f $finalExe, $sw.Elapsed.TotalSeconds, $exeSha.Substring(0,16), $manifestPath)
return $finalExe
