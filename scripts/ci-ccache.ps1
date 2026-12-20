# Installs the ccache of the Windows builds of CI, and its settings for precompiled headers
# (cmake/HighRavenPrecompiled.cmake). The one on GitHub's runners is too old for them: they need
# 4.14.4, as older versions can serve an object of a header that has changed since.

$ErrorActionPreference = 'Stop'

$Version = '4.14.4'
$Sha256 = 'e3084bd3660319dd27d561edb95e33a926b11ca1617985ea50ed8a2ec24fe80e'

if (-not $env:GITHUB_ENV) {
    throw 'This script is for GitHub Actions only: it changes the environment of the next steps.'
}

$Name = "ccache-$Version-windows-x86_64"
$Zip = Join-Path $env:RUNNER_TEMP "$Name.zip"
Invoke-WebRequest "https://github.com/ccache/ccache/releases/download/v$Version/$Name.zip" `
    -OutFile $Zip -MaximumRetryCount 3 -RetryIntervalSec 5
if ((Get-FileHash $Zip -Algorithm SHA256).Hash -ne $Sha256) {
    throw "$Zip is not the file that this script expects."
}
Expand-Archive $Zip -DestinationPath $env:RUNNER_TEMP -Force

$Folder = Join-Path $env:RUNNER_TEMP $Name
# Not piped to Select-Object -First, which stops the program and can leave no exit code.
$Installed = & (Join-Path $Folder 'ccache.exe') --version
if ($LASTEXITCODE -ne 0) { throw "$Folder\ccache.exe does not start." }
Write-Host $Installed[0]
Add-Content $env:GITHUB_PATH $Folder

# PCH_EXTSUM: read the checksum beside each precompiled header, not its 300 MB, for every file.
# DEPEND: learn the headers of a file from the compiler, instead of running the preprocessor first.
# MAXSIZE: the precompiled headers take 400 MB.
Add-Content $env:GITHUB_ENV @(
    'CCACHE_SLOPPINESS=pch_defines,time_macros'
    'CCACHE_PCH_EXTSUM=true'
    'CCACHE_DEPEND=true'
    'CCACHE_MAXSIZE=1G'
)
