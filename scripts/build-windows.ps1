param(
    [string]$MsysRoot = 'C:\msys64',
    [ValidateSet('all', 'PlayRX', 'PlayRX_sim', 'PlayLeagueCam', 'gen_testsignal', 'check_hdz', 'test_crsf', 'test_frame_limit')]
    [string]$Target = 'all',
    [ValidateRange(1, 128)]
    [int]$Jobs = [Math]::Max(1, [Math]::Min(8, [Environment]::ProcessorCount - 1))
)

$ErrorActionPreference = 'Stop'
$bash = Join-Path $MsysRoot 'usr\bin\bash.exe'
if (-not (Test-Path -LiteralPath $bash)) {
    throw "MSYS2 was not found at $MsysRoot. Install MSYS2 and run scripts/setup-msys2.sh in UCRT64 first."
}

$env:MSYSTEM = 'UCRT64'
$env:CHERE_INVOKING = '1'
$env:PLAYRX_SOURCE_DIR = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$env:PLAYRX_BUILD_JOBS = $Jobs.ToString()
$env:PLAYRX_BUILD_TARGET = $Target

& $bash --login -c 'set -euo pipefail; cd "$(cygpath -u "$PLAYRX_SOURCE_DIR")"; cmake -S . -B build -G Ninja; cmake --build build --parallel "$PLAYRX_BUILD_JOBS" --target "$PLAYRX_BUILD_TARGET"'
if ($LASTEXITCODE -ne 0) {
    throw "Play RX build failed (exit code $LASTEXITCODE)."
}
