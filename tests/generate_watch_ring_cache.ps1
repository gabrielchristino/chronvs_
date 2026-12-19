param([switch]$Mother, [switch]$Compact, [switch]$Generate)
$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    New-Item -ItemType Directory -Force '.pio/host-tests' | Out-Null
    $lvglRoot = '.vendor-reference/example/ESP-IDF-5.3.2/ESP32-S3-Touch-LCD-1.46-Test/components/lvgl__lvgl'
    $sources = @(rg --files "$lvglRoot/src" -g '*.c')
    $kind = if ($Mother) { 'mother' } else { 'ring' }
    if ($Mother -and $Compact) { throw 'The compact cache already includes the main disk' }
    $hostName = if ($Compact) { 'compact-background' } else { $kind }
    $exe = ".pio/host-tests/generate-watch-$hostName-cache.exe"
    $generatedPath = ".pio/host-tests/watch_${hostName}_cache.h"
    $checkedInPath = if ($Compact) { 'src/c3/watch_background.h' } else { "src/apps/watch_${kind}_cache.h" }
    $compactFlags = @(if ($Compact) { '-DCHRONVS_COMPACT_C3', '-I', 'src/c3' })
    $arguments = @('-std=c11', '-O2', '-DLV_ASSERT_HANDLER=abort();', '-include', 'stdlib.h',
        '-DLV_CONF_INCLUDE_SIMPLE', '-DLV_CIRCLE_CACHE_SIZE=8') + $compactFlags + @('-I', 'src',
        '-I', 'tests/Relogio_stubs', '-I', $lvglRoot, "tests/generate_watch_${kind}_cache.c") +
        $sources + @('-Wl,--wrap=lv_draw_mask_radius_init', '-lm', '-o', $exe)
    ($arguments | ForEach-Object { '"' + $_.Replace('\','/') + '"' }) |
        Set-Content '.pio/host-tests/generate-watch-ring-cache.rsp'
    & gcc '@.pio/host-tests/generate-watch-ring-cache.rsp'
    if ($LASTEXITCODE -ne 0) { throw "$kind cache generator compilation failed" }
    & "./$exe" $generatedPath
    if ($LASTEXITCODE -ne 0) { throw "$kind cache generation failed" }
    if ($Generate) { return }
    $generated = (Get-Content $generatedPath -Raw).Replace("`r`n","`n").TrimEnd()
    $checkedIn = (Get-Content $checkedInPath -Raw).Replace("`r`n","`n").TrimEnd()
    if ($generated -ne $checkedIn) { throw "Regenerated cache differs; review $generatedPath" }
    Write-Output 'Generated cache matches the checked-in source.'
} finally { Pop-Location }
