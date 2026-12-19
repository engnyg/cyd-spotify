# Run the host (native) unit tests with MSYS2's ucrt64 g++.
# Usage: powershell -ExecutionPolicy Bypass -File tools/test.ps1 [-f test_name ...]
$ErrorActionPreference = 'Stop'
$env:PATH = "C:\msys64\ucrt64\bin;$env:PATH"
$pio = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\pio.exe'
& $pio test -e native @args
exit $LASTEXITCODE
