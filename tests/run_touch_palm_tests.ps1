$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    New-Item -ItemType Directory -Force '.pio/host-tests' | Out-Null
    & gcc -std=gnu11 -O0 -Wall -Wextra -Werror -I src tests/touch_palm_test.c src/c3/touch_palm.c `
        -o .pio/host-tests/touch_palm_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Palm compilation failed' }
    & ./.pio/host-tests/touch_palm_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Palm tests failed' }
} finally {
    Pop-Location
}
