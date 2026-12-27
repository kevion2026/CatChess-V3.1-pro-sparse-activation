# Pure macro-resolution functions shared by build_engine.ps1 and tests.
# Keep this file free of side effects so Pester/powershell tests can dot-source it safely.

function Get-BaseDefines {
    return @(
        "-O3", "-march=native", "-std=gnu++17", "-funroll-loops",
        "-fno-exceptions", "-fno-rtti", "-I.", "-I../vendor/geolite",
        "-DCATCHESS_NO_TRACE", "-DCATCHESS_V2", "-DCATCHESS_V52", "-DCATCHESS_MAX21",
        "-DPRO2_SEARCH", "-DV3_IMPROVED_SEARCH", "-DUSE_GEO",
        "-DV3_LAZY_ACC", "-DV3_CORRECTION", "-DV3_QCHECKS",
        "-DV3_ROOT_LMR", "-DV3_DEEP_ROOT", "-DV3_PARTIAL_ROOT",
        "-DV3_LONG_PLAN", "-DV3_MATE_PROBE", "-DV9_PREDICT_TREE",
        "-DV4_TT_EVAL", "-DV4_PROBCUT", "-DV4_CAPTURE_HISTORY", "-DV4_LAZY_ORDER",
        "-DV4_EARLY_QTT", "-DV3_LAZY_SEE",
        "-DV6_DEEP_SELECTIVE", "-DV6_DEEP_BEAM", "-DV7_WIDE_DEEP_BEAM",
        "-DV7_ASPIRATION", "-DV6_LONG_JUMP",
        "-DV4_FAST_MOVES", "-DV4_FAST_CHECK", "-DV5_BITBOARD_GEOMETRY", "-DV6_SORT_ONCE",
        "-DV6_SHARED_WIDTH=48", "-DV6_PALACE_WIDTH=24", "-DV6_RELATION_WIDTH=24",
        '-DV6_COMPACT_WEIGHTS_HEADER="v6_compact_weights_v3plus.h"',
        '-DV6_SPARSE_WEIGHTS_HEADER="sparse_tree_v3pro32x460_weights.h"',
        "-DCATCHESS_V6", "-DCATCHESS_V6_COMPACT", "-DCATCHESS_V3_PLUS",
        "-DV62_PRO_WORKERS", "-DPRO_MAX_WORKERS=8", "-DV3PRO_ENGINE", "-DFLASH2_TT_BITS=24"
    )
}

function Split-DefineTokens {
    param([object[]]$Items)
    $out = New-Object System.Collections.Generic.List[string]
    foreach ($it in $Items) {
        if ($null -eq $it) { continue }
        $s = [string]$it
        if ([string]::IsNullOrWhiteSpace($s)) { continue }
        foreach ($tok in ($s -split '[,;\s'']+')) {
            $t = $tok.Trim()
            if (-not $t) { continue }
            $t = $t -replace '^-+D', '' -replace '^-D', ''
            # Also tolerate inputs like "-DFOO"
            if ($t.StartsWith("-D")) { $t = $t.Substring(2) }
            if ($t.Length -gt 0) { $out.Add($t) }
        }
    }
    return $out.ToArray()
}

function Get-MacroName {
    param([string]$Token)
    $t = $Token.Trim()
    if ($t.StartsWith("-D")) { $t = $t.Substring(2) }
    $eq = $t.IndexOf('=')
    if ($eq -ge 0) { $t = $t.Substring(0, $eq) }
    return $t.Trim()
}

function Resolve-EngineDefines {
    [CmdletBinding()]
    param(
        [object[]]$ExtraDefines = @(),
        [object[]]$OmitDefines = @(),
        [switch]$NoPlan,
        [switch]$LegacyRootOrder,
        [string]$WeightsHeader = "sparse_tree_v3pro32x460_weights.h",
        [string]$EngineBuildId = ""
    )
    # Base flags (non -D) are preserved in their original order.
    $flags = New-Object System.Collections.Generic.List[string]
    $macroMap = [ordered]@{}

    $base = @(Get-BaseDefines)
    if (-not $NoPlan) { $base += @("-DV31_PLAN", "-DV31_PLAN_STATS") }
    if ($LegacyRootOrder) { $base += @("-DV31_LEGACY_ROOT_ORDER") }
    $base = @($base | ForEach-Object {
        if ($_ -like '-DV6_SPARSE_WEIGHTS_HEADER=*') {
            "-DV6_SPARSE_WEIGHTS_HEADER=`"$WeightsHeader`""
        } else { $_ }
    })

    foreach ($f in $base) {
        if ($f.StartsWith("-D")) {
            $m = Get-MacroName $f
            $macroMap[$m] = $f
        } else {
            $flags.Add($f)
        }
    }

    $extraTokens = @(Split-DefineTokens $ExtraDefines)
    $extraNames = @{}
    foreach ($tok in $extraTokens) {
        $m = Get-MacroName $tok
        if ($m -notmatch '^[A-Za-z_][A-Za-z0-9_]*$') { throw "Invalid macro token in ExtraDefines: '$tok'" }
        $defStr = "-D$tok"
        if ($macroMap.Contains($m)) {
            Write-Verbose "Macro override: replacing $($macroMap[$m]) with $defStr"
            $macroMap.Remove($m)
        }
        $macroMap[$m] = $defStr
        $extraNames[$m] = $true
    }

    $omitTokens = @(Split-DefineTokens $OmitDefines)
    $omitNames = New-Object System.Collections.Generic.List[string]
    foreach ($tok in $omitTokens) {
        $m = Get-MacroName $tok
        if ($m -notmatch '^[A-Za-z_][A-Za-z0-9_]*$') { throw "Invalid macro token in OmitDefines: '$tok'" }
        $omitNames.Add($m)
    }
    # V31_PLAN and V31_PLAN_STATS must always stay in sync.
    if ($omitNames -contains 'V31_PLAN' -or $omitNames -contains 'V31_PLAN_STATS') {
        foreach ($m in @('V31_PLAN', 'V31_PLAN_STATS')) {
            if ($extraNames.ContainsKey($m)) {
                throw "Cannot omit $m while ExtraDefines explicitly re-adds it; V31_PLAN and V31_PLAN_STATS must stay together."
            }
            if ($omitNames -notcontains $m) { $omitNames.Add($m) }
        }
    }

    foreach ($m in ($omitNames | Select-Object -Unique)) {
        $matching = @($macroMap.Keys | Where-Object { $_ -eq $m })
        if ($matching.Count -eq 0) {
            if ($NoPlan -and ($m -eq 'V31_PLAN' -or $m -eq 'V31_PLAN_STATS')) { continue }
            throw "OmitDefines entry '$m' matched no defined macro (already omitted or never defined). Refusing silent no-op."
        }
        foreach ($k in $matching) { $macroMap.Remove($k) }
    }

    $out = New-Object System.Collections.Generic.List[string]
    foreach ($f in $flags) { $out.Add($f) }
    foreach ($k in $macroMap.Keys) { $out.Add($macroMap[$k]) }
    if ($EngineBuildId) {
        $out.Add('-DENGINE_BUILD_ID="' + $EngineBuildId + '"')
    }
    return $out.ToArray()
}
