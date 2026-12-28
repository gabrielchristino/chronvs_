# Renders the watch screens on the PC (tests/ui_render) into PNG files in
# .pio/host-tests/ui-render. Same LVGL 8.3.11 and lv_conf.h as the firmware;
# hardware and Bluetooth calls become generated no-op stubs.
#   .\tests\run_ui_render.ps1
# -Badge 0x55634F tries another launcher icon background.
param([switch]$Scale3, [string]$Badge)
$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    $out = '.pio/host-tests/ui-render'
    New-Item -ItemType Directory -Force $out | Out-Null
    $lvgl = 'managed_components/lvgl__lvgl'
    $lvglSources = @(Get-ChildItem -Recurse "$lvgl/src" -Filter *.c | ForEach-Object { $_.FullName })
    $project = @(Get-ChildItem src/apps, src/core, src/ui, src/services -Filter *.c | ForEach-Object { $_.FullName }) +
        @('src/c3/settings_app.c', 'src/c3/emoji_font.c', 'src/c3/emoji_order.c', 'src/c3/text_composer.c', 'src/c3/phone_notification_ui.c', 'src/c3/sleep_plan.c', 'src/c3/sleep_schedule.c' | Where-Object { Test-Path $_ })
    $common = @('-std=gnu11', '-O1', '-w', '-D_POSIX_THREAD_SAFE_FUNCTIONS', '-include', 'tests/ui_render/stubs/host_prelude.h', '-DLV_CONF_INCLUDE_SIMPLE', '-I', 'tests/ui_render', '-I', 'tests/ui_render/stubs',
        '-I', 'src', '-I', $lvgl)
    if ($Badge) { $common += "-DCHRONVS_ICON_BADGE=$Badge" }
    $objects = Join-Path $out 'obj'
    New-Item -ItemType Directory -Force $objects | Out-Null
    # LVGL is compiled once into a library; the project every time.
    $lib = Join-Path $out 'liblvgl.a'
    if (-not (Test-Path $lib)) {
        $lvObjects = foreach ($source in $lvglSources) {
            $object = Join-Path $objects ('lv_' + [IO.Path]::GetFileNameWithoutExtension($source) + '.o')
            & gcc @common -c $source -o $object
            if ($LASTEXITCODE -ne 0) { throw "LVGL: $source" }
            $object
        }
        & ar rcs $lib @lvObjects
    }
    $stubs = Join-Path $out 'host_stubs.c'
    Set-Content $stubs '/* Generated: functions the screens reference but do not need on the PC. */'
    $exe = Join-Path $out 'ui_render.exe'
    $link = @('tests/ui_render/ui_render.c', 'tests/ui_render/host_data.c') + $project + @($stubs, $lib, '-lm', '-o', $exe)
    for ($attempt = 0; $attempt -lt 4; $attempt++) {
        $log = & gcc @common @link 2>&1 | Out-String
        if ($LASTEXITCODE -eq 0) { break }
        $missing = [regex]::Matches($log, "undefined reference to ``([A-Za-z_][A-Za-z0-9_]*)'") |
            ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique
        if (-not $missing) { Write-Host $log; throw 'Compilation failed' }
        $missing | ForEach-Object { "long long $_() { return 0; }" } | Add-Content $stubs
    }
    if ($LASTEXITCODE -ne 0) { Write-Host $log; throw 'Link failed' }
    Get-ChildItem $out -Filter *.bmp | Remove-Item
    & $exe $out
    if ($LASTEXITCODE -ne 0) { throw 'Render failed' }
    $scale = if ($Scale3) { 3 } else { 2 }
    & python -c "import sys,glob,os;from PIL import Image
for p in glob.glob(os.path.join(sys.argv[1],'*.bmp')):
    im=Image.open(p).convert('RGB');im.save(p[:-4]+'.png');im.resize((im.width*int(sys.argv[2]),)*2,Image.NEAREST).save(p[:-4]+'_x.png');os.remove(p)" $out $scale
} finally { Pop-Location }
