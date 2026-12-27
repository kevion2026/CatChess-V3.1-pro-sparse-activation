# ASCII-only unit tests for engine_flags.ps1 macro resolution and build_engine.ps1 pre-checks.
# Run: powershell -NoProfile -ExecutionPolicy Bypass -File scripts/tests/test_build_flags.ps1
$ErrorActionPreference = "Stop"
$testDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$scriptsDir = Split-Path -Parent $testDir
$goRoot = Split-Path -Parent $scriptsDir

. (Join-Path $scriptsDir "engine_flags.ps1")

function Assert-True($cond, $msg) { if (-not $cond) { throw "ASSERT FAILED: $msg" } }
function Assert-Throws([scriptblock]$sb, $msg) {
    $threw = $false
    try { & $sb | Out-Null } catch { $threw = $true }
    Assert-True $threw $msg
}

# 1. Space-separated Omit and =value macro names
$r = Resolve-EngineDefines -OmitDefines 'V6_SHARED_WIDTH FLASH2_TT_BITS'
Assert-True (-not ($r | Where-Object { $_ -like '-DV6_SHARED_WIDTH*' })) 'Omit space V6_SHARED_WIDTH failed'
Assert-True (-not ($r | Where-Object { $_ -like '-DFLASH2_TT_BITS*' })) 'Omit FLASH2_TT_BITS failed'

# 2. Omit with -D prefix and comma-separated
$r = Resolve-EngineDefines -OmitDefines '-DV3_PARTIAL_ROOT,V3_ROOT_LMR'
Assert-True ($r -notcontains '-DV3_PARTIAL_ROOT') 'Omit with -D prefix failed'
Assert-True ($r -notcontains '-DV3_ROOT_LMR') 'Comma-separated Omit failed'

# 3. Unmatched Omit must throw
Assert-Throws { Resolve-EngineDefines -OmitDefines 'MACRO_DOES_NOT_EXIST_ABC123' } 'Unmatched Omit did not throw'

# 4. PLAN / PLAN_STATS stay together
$r = Resolve-EngineDefines -OmitDefines 'V31_PLAN'
Assert-True (-not ($r | Where-Object { $_ -like '-DV31_PLAN*' })) 'Omit V31_PLAN left PLAN_STATS behind'
$r = Resolve-EngineDefines -NoPlan -OmitDefines 'V31_PLAN'
Assert-True (-not ($r | Where-Object { $_ -like '-DV31_PLAN*' })) 'NoPlan + Omit V31_PLAN failed'
Assert-Throws { Resolve-EngineDefines -OmitDefines 'V31_PLAN' -ExtraDefines 'V31_PLAN_STATS' } 'Conflicting Omit+Extra on PLAN pair did not throw'

# 5. ExtraDefines overrides base valued macro cleanly without duplicate -D
$r = Resolve-EngineDefines -ExtraDefines 'V6_SHARED_WIDTH=64'
$sw = @($r | Where-Object { $_ -like '-DV6_SHARED_WIDTH*' })
Assert-True ($sw.Count -eq 1 -and $sw[0] -eq '-DV6_SHARED_WIDTH=64') "Expected single -DV6_SHARED_WIDTH=64, got $($sw -join ',')"

# 6. WeightsHeader substitution
$r = Resolve-EngineDefines -WeightsHeader 'custom_weights.h'
Assert-True ($r -contains '-DV6_SPARSE_WEIGHTS_HEADER="custom_weights.h"') 'WeightsHeader substitution failed'

# 7. Build script rejects release-dir output and unknown macro before invoking g++
Assert-Throws { & (Join-Path $scriptsDir 'build_engine.ps1') -Name bad_rel_test -OutputDir (Join-Path $goRoot '..\CatChess-V3-pro-release') } 'Release-dir output was not refused'
Assert-Throws { & (Join-Path $scriptsDir 'build_engine.ps1') -Name bad_macro_test -ExtraDefines 'THIS_MACRO_DOES_NOT_EXIST_999' -OutputDir (Join-Path $goRoot '.gotmp\test_bad_macro') } 'Unknown ExtraDefines macro was not refused'

Write-Host 'All build flag unit tests passed.'
