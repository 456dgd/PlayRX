param([string]$MsysRoot = 'C:\msys64')
$ErrorActionPreference = 'Stop'
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$env:MSYSTEM = 'UCRT64'
$env:CHERE_INVOKING = '1'
$env:PLAYRX_PACKAGE_ROOT = $projectRoot
& (Join-Path $MsysRoot 'usr\bin\bash.exe') --login -c 'set -euo pipefail; cd "$(cygpath -u "$PLAYRX_PACKAGE_ROOT")"; bash scripts/package.sh'
if ($LASTEXITCODE -ne 0) { throw 'Package staging failed.' }
$version = (Get-Content -LiteralPath (Join-Path $projectRoot 'VERSION') -Raw).Trim()
$stagingRoot = Join-Path $projectRoot "dist\stage\PlayRX-$version"
Copy-Item -LiteralPath (Join-Path $projectRoot 'docs\LOCALIZATION-ZH.md') -Destination (Join-Path $stagingRoot '翻译修改说明.md') -Force
Copy-Item -LiteralPath (Join-Path $projectRoot 'docs\VALIDATION-ZH.md') -Destination (Join-Path $stagingRoot '验证记录.md') -Force
$archivePath = Join-Path $projectRoot "dist\PlayRX-Portable-$version-zh-CN.zip"
Compress-Archive -Path (Join-Path $stagingRoot '*') -DestinationPath $archivePath -Force
Write-Output "Portable package: $archivePath"
