$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    New-Item -ItemType Directory -Force '.pio/host-tests' | Out-Null
    & gcc -std=gnu11 -O0 -Wall -Wextra -Werror -I src tests/sleep_plan_test.c src/c3/sleep_plan.c `
        -o .pio/host-tests/sleep_plan_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Sleep plan compilation failed' }
    & ./.pio/host-tests/sleep_plan_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Sleep plan tests failed' }
} finally {
    Pop-Location
}
