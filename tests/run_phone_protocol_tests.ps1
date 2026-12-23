$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    New-Item -ItemType Directory -Force '.pio/host-tests' | Out-Null
    & gcc -std=gnu11 -O0 -Wall -Wextra -Werror -I src tests/phone_protocol_test.c `
        src/c3/phone_protocol.c src/c3/phone_notification_protocol.c src/c3/phone_features_protocol.c src/c3/phone_emoji_text.c src/c3/phone_photo_protocol.c src/c3/phone_log_protocol.c src/c3/phone_ota_protocol.c src/c3/phone_sync_protocol.c src/services/watch_face_spec.c `
        -o .pio/host-tests/phone_protocol_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Phone protocol compilation failed' }
    & ./.pio/host-tests/phone_protocol_test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Phone protocol tests failed' }
} finally {
    Pop-Location
}
