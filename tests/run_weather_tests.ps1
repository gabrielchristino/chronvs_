$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    New-Item -ItemType Directory -Force '.pio/host-tests' | Out-Null
    & gcc -std=c11 -O0 -Wall -Wextra -Werror -I tests/weather_stubs -I tests/Relogio_stubs -I src `
        tests/weather_test.c src/services/weather_data.c -lm -o .pio/host-tests/weather_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Weather host compilation failed' }
    & ./.pio/host-tests/weather_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Weather service tests failed' }
    & gcc -std=c11 -Wall -Wextra -Werror -I tests/weather_stubs -I tests/Relogio_stubs -I src tests/wifi_session_test.c -o .pio/host-tests/wifi_session_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Wi-Fi session compilation failed' }
    & ./.pio/host-tests/wifi_session_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Wi-Fi session tests failed' }
} finally { Pop-Location }
