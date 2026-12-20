# Installs NSIS, which makes the setup, where GitHub's runner comes without it: windows-2022 has it,
# windows-2025 and the larger runners do not. It is the version of windows-2022, so that both make
# the same setup.

$ErrorActionPreference = 'Stop'

$Version = '3.10'

if (-not $env:GITHUB_PATH) {
    throw 'This script is for GitHub Actions only: it installs a program on the computer.'
}

if (Get-Command makensis -ErrorAction SilentlyContinue) {
    Write-Host "NSIS $(& makensis /VERSION) is already there"
    exit 0
}

& choco install nsis --version $Version --yes --no-progress
if ($LASTEXITCODE -ne 0) { throw "Chocolatey could not install NSIS $Version." }

$Folder = Join-Path ${env:ProgramFiles(x86)} 'NSIS'
Write-Host "Installed NSIS $(& (Join-Path $Folder 'makensis.exe') /VERSION)"
Add-Content $env:GITHUB_PATH $Folder
