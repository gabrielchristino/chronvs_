$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    New-Item -ItemType Directory -Force '.pio/host-tests' | Out-Null
    & gcc -std=c11 -Wall -Wextra -Werror -I tests/Relogio_stubs -I src tests/Notas_test.c src/core/Notas_text.c -o .pio/host-tests/Notas_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Notas compilation failed' }
    & ./.pio/host-tests/Notas_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Notas tests failed' }
} finally { Pop-Location }
