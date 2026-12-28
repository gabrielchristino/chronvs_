$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    New-Item -ItemType Directory -Force '.pio/host-tests' | Out-Null
    & gcc -std=gnu11 -O0 -Wall -Wextra -Werror -include tests/ui_render/stubs/host_prelude.h -DLV_CONF_INCLUDE_SIMPLE `
        -I tests/emoji_stubs -I tests/ui_render -I tests/ui_render/stubs -I src -isystem managed_components/lvgl__lvgl `
        tests/emoji_order_test.c src/c3/emoji_order.c src/c3/emoji_font.c -o .pio/host-tests/emoji_order_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Emoji order compilation failed' }
    & ./.pio/host-tests/emoji_order_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Emoji order tests failed' }
} finally {
    Pop-Location
}
