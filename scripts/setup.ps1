# Downloads the prebuilt Qt that High Raven builds against, on Windows. It goes into the folder
# named by the QT_ROOT environment variable, for a Qt folder that several projects share, or else
# into .qt/ at the repository root. Requires uv (https://docs.astral.sh/uv/).
#
# The Qt version is pinned here, in setup.sh and in CMakePresets.json: change all three together.

$ErrorActionPreference = 'Stop'

$QtVersion = '6.10.3'
$QtArch = 'win64_msvc2022_64'
$QtArchDir = 'msvc2022_64'

$Root = Split-Path -Parent $PSScriptRoot
$QtRoot = if ($env:QT_ROOT) { $env:QT_ROOT } else { Join-Path $Root '.qt' }
$QtDir = Join-Path $QtRoot "$QtVersion\$QtArchDir"

# Each part that must be there, so that a shared Qt folder made for another project, with fewer
# modules, gets the missing ones.
$Parts = @(
    'lib\cmake\Qt6HttpServer',
    'lib\cmake\Qt6WebSockets',
    'lib\cmake\Qt6WebEngineWidgets',
    'plugins\imageformats\qsvg.dll',
    'plugins\imageformats\qwebp.dll'
)
$Missing = @($Parts | Where-Object { -not (Test-Path (Join-Path $QtDir $_)) })
if ($Missing.Count -eq 0) {
    Write-Host "Qt $QtVersion already installed at $QtDir"
    exit 0
}

if (-not (Get-Command uv -ErrorAction SilentlyContinue)) {
    Write-Error 'uv is required. Install it from https://docs.astral.sh/uv/ and run this script again.'
}

& uv run --locked --script (Join-Path $PSScriptRoot 'setup.qt.py') install-qt windows desktop $QtVersion $QtArch -O $QtRoot `
    --archives qtbase qtsvg qtdeclarative -m qthttpserver qtwebsockets qtimageformats `
    qtwebengine qtwebchannel qtpositioning # for the pages of sessions
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "Qt $QtVersion installed at $QtDir"
