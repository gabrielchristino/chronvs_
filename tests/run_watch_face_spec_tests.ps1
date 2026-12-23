$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    New-Item -ItemType Directory -Force '.pio/host-tests' | Out-Null
    & gcc -std=gnu11 -O0 -Wall -Wextra -Werror -I src tests/watch_face_spec_test.c src/services/watch_face_spec.c `
        -o .pio/host-tests/watch_face_spec_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Watch face spec compilation failed' }
    & ./.pio/host-tests/watch_face_spec_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Watch face spec tests failed' }
} finally {
    Pop-Location
}
