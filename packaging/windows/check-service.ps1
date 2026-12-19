# Tries the collector as a Windows service: installs a test copy under a name of its own, starts it,
# asks it, stops it, ends it by force and sees it come back, brings it up to date, moves a collector
# into it, and removes it. The installed High Raven and its service, when there are any, are left
# alone. Cleans up also after a failure.
#
# Needs a PowerShell that runs as administrator, and a folder with the finished programs, which can
# be the one of an installed copy. To make one from a build:
#
#   cmake --install build/windows --config Release --prefix <folder>
#   powershell -ExecutionPolicy Bypass -File packaging\windows\check-service.ps1 <folder>
#
# It takes about two minutes.

param([Parameter(Mandatory)] [string]$Folder)

$ErrorActionPreference = 'Stop'
$administrator = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
if (-not $administrator.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Host 'This needs a PowerShell that runs as administrator.'
    exit 2
}
$program = (Resolve-Path (Join-Path $Folder 'highraven-collector.exe')).Path
# Made by the command itself, so only their names.
$mark = [Guid]::NewGuid().ToString('N').Substring(0, 8)
$data = Join-Path $env:ProgramData "High Raven check $mark" # with spaces, as the real one
$collector = Join-Path $data 'collector'
$userData = Join-Path ([IO.Path]::GetTempPath()) "highraven-service-$mark"
$service = $null
$ownFolder = $null
$failures = 0

function Test-That([string]$What, [bool]$Is) {
    if ($Is) { Write-Host "ok      $What"; return }
    Write-Host "FAILED  $What"
    $script:failures++
}

# Gives what it says and its exit code. An array as the last part is passed on as arguments.
function Invoke-Collector([string]$Root, [string[]]$Arguments) {
    $before = $ErrorActionPreference
    $ErrorActionPreference = 'Continue' # or PowerShell 5.1 takes a line on stderr for a failure
    $said = & $program --data $Root @Arguments 2>&1 | ForEach-Object { "$_" } | Out-String
    $ErrorActionPreference = $before
    return [pscustomobject]@{ Code = $LASTEXITCODE; Said = $said.Trim() }
}

function Invoke-Service([string[]]$Arguments) { Invoke-Collector $data (@('service') + $Arguments) }

function Wait-Until([scriptblock]$Condition, [int]$Seconds = 30) {
    $until = (Get-Date).AddSeconds($Seconds)
    while ((Get-Date) -lt $until) {
        if (& $Condition) { return $true }
        Start-Sleep -Milliseconds 200
    }
    return $false
}

function Get-ServiceProcess {
    $found = Get-CimInstance Win32_Service -Filter "Name='$service'"
    if ($found) { return $found.ProcessId }
    return 0
}

function Get-Fingerprint([string]$Folder) {
    (Get-Content (Join-Path $Folder 'pairing.json') -Raw | ConvertFrom-Json).fingerprint
}

# /healthz without a token, as a monitor would ask. curl.exe comes with Windows.
function Get-Health {
    $port = (Get-Content (Join-Path $collector 'pairing.json') -Raw | ConvertFrom-Json).port
    $code = & "$env:SystemRoot\System32\curl.exe" -s -k -o NUL -w '%{http_code}' --max-time 10 "https://127.0.0.1:$port/healthz"
    return $code
}

try {
    # ---- Before
    $first = Invoke-Service @('status')
    if ($first.Said -match 'there is no service (HighRavenCollector-[0-9a-f]+)') { $service = $Matches[1] }
    else { throw "unexpected: $($first.Said)" }
    $ownFolder = Join-Path $env:ProgramFiles "High Raven Collector ($service)"
    Write-Host "Service $service, data in $data"

    # ---- A folder that others could have prepared
    $null = New-Item -ItemType Directory $data
    $answer = Invoke-Service @('install')
    Test-That 'refuses a data folder that it did not make' ($answer.Code -ne 0 -and $answer.Said -match 'is there already')
    Test-That 'and then sets up nothing' (-not (Get-Service $service -ErrorAction SilentlyContinue))
    Remove-Item $data

    # ---- Installing
    $answer = Invoke-Service @('install')
    Test-That "installs: $($answer.Said)" ($answer.Code -eq 0)
    $setUp = Get-CimInstance Win32_Service -Filter "Name='$service'"
    Test-That 'runs' ($setUp.State -eq 'Running')
    Test-That 'starts with the computer' ($setUp.StartMode -eq 'Auto')
    Test-That "has an account of its own: $($setUp.StartName)" ($setUp.StartName -eq "NT SERVICE\$service")
    Test-That "has its program in quotes: $($setUp.PathName)" ($setUp.PathName.StartsWith("`"$ownFolder\highraven-collector.exe`" "))
    $failure = (& "$env:SystemRoot\System32\sc.exe" qfailure $service | Out-String)
    Test-That 'is started again after 5 s, 1 min and 5 min' ($failure -match '(?s)5000\D.*60000\D.*300000\D')
    $privileges = (& "$env:SystemRoot\System32\sc.exe" qprivs $service | Out-String)
    Test-That 'has one privilege only' (([regex]::Matches($privileges, 'Se\w+Privilege') | ForEach-Object Value) -join ' ' -eq 'SeChangeNotifyPrivilege')

    # By their IDs, as the names are in the language of Windows.
    $allowed = 'S-1-5-18', 'S-1-5-32-544', ([Security.Principal.NTAccount]"NT SERVICE\$service").Translate([Security.Principal.SecurityIdentifier]).Value
    foreach ($path in $data, $collector, (Join-Path $collector 'identity.pem'), (Join-Path $collector 'collector.db'), (Join-Path $collector 'collector.log')) {
        $others = (Get-Acl $path).GetAccessRules($true, $true, [Security.Principal.SecurityIdentifier]) |
            Where-Object { $allowed -notcontains $_.IdentityReference.Value }
        Test-That "nobody else can open $(Split-Path $path -Leaf)" (-not $others)
    }
    $writers = (Get-Acl $ownFolder).GetAccessRules($true, $true, [Security.Principal.SecurityIdentifier]) |
        Where-Object { $_.IdentityReference.Value -in 'S-1-5-32-545', 'S-1-5-11', 'S-1-1-0' -and
            $_.FileSystemRights -band [Security.AccessControl.FileSystemRights]'WriteData, AppendData, Delete, ChangePermissions' }
    Test-That 'users cannot change its program' (-not $writers)

    # ---- In use
    Test-That '/healthz answers' ((Get-Health) -eq '200')
    $answer = Invoke-Service @('status')
    Test-That 'status asks the collector in it' ($answer.Code -eq 0 -and $answer.Said -match '0 sessions')
    $answer = Invoke-Service @('machines')
    Test-That 'and so does machines' ($answer.Code -eq 0 -and $answer.Said -match 'no machine is paired')
    $secret = (Get-Content (Join-Path $collector 'pairing.json') -Raw | ConvertFrom-Json).secret
    $log = Get-Content (Join-Path $collector 'collector.log') -Raw
    Test-That 'writes a log' ($log -match 'listening at')
    Test-That 'with no token in it' ($log -notmatch $secret -and $log -notmatch 'hr[oru]_')

    # ---- Stopping
    $answer = Invoke-Service @('stop')
    Test-That 'stops' ($answer.Code -eq 0 -and (Get-Service $service).Status -eq 'Stopped')
    Test-That 'leaves no -wal file' (-not (Test-Path (Join-Path $collector 'collector.db-wal')))
    Start-Sleep -Seconds 7
    Test-That 'stays stopped, as it was asked to' ((Get-Service $service).Status -eq 'Stopped')

    # ---- A crash
    $answer = Invoke-Service @('start')
    Test-That 'starts again' ($answer.Code -eq 0)
    $process = Get-ServiceProcess
    Stop-Process -Id $process -Force
    Test-That 'comes back by itself after a crash' (Wait-Until { $now = Get-ServiceProcess; $now -ne 0 -and $now -ne $process })
    Test-That 'and answers' (Wait-Until { (Get-Health) -eq '200' })

    # ---- The same again, as after an upgrade
    $fingerprint = Get-Fingerprint $collector
    $process = Get-ServiceProcess
    $answer = Invoke-Service @('install')
    Test-That 'installs over itself' ($answer.Code -eq 0)
    Test-That 'as a new process' ((Get-ServiceProcess) -notin 0, $process)
    Test-That 'and is the same collector' ((Get-Fingerprint $collector) -eq $fingerprint)
    Test-That 'with nothing left over' (-not (Test-Path "$ownFolder.old") -and -not (Test-Path "$ownFolder.new"))

    # ---- Removing
    $answer = Invoke-Service @('uninstall')
    Test-That 'uninstalls' ($answer.Code -eq 0 -and -not (Get-Service $service -ErrorAction SilentlyContinue))
    Test-That 'removes its program' (-not (Test-Path $ownFolder))
    Test-That 'leaves the data' (Test-Path (Join-Path $collector 'collector.db'))
    Remove-Item $data -Recurse -Force

    # ---- Moving a collector into it
    $run = Start-Process $program -ArgumentList '--data', "`"$userData`"", 'run' -PassThru -WindowStyle Hidden
    Test-That 'a collector of the user runs' (Wait-Until { (Invoke-Collector $userData @('status')).Code -eq 0 })
    $answer = Invoke-Service @('install', '--move-data', $userData)
    Test-That 'is not moved while it runs' ($answer.Code -ne 0 -and $answer.Said -match 'Stop it first')
    $null = Invoke-Collector $userData @('stop')
    $null = $run.WaitForExit(15000)
    $fingerprint = Get-Fingerprint (Join-Path $userData 'collector')
    $answer = Invoke-Service @('install', '--move-data', $userData)
    Test-That "moves: $($answer.Said)" ($answer.Code -eq 0)
    Test-That 'and is the same collector' ((Get-Fingerprint $collector) -eq $fingerprint)
    Test-That 'puts the old files aside' (Test-Path (Join-Path $userData 'collector\moved\identity.pem'))
    Test-That 'uninstalls again' ((Invoke-Service @('uninstall')).Code -eq 0)
}
catch {
    Write-Host "FAILED  $_"
    $failures++
}
finally {
    if ($service -and (Get-Service $service -ErrorAction SilentlyContinue)) {
        $log = Join-Path $collector 'collector.log'
        if (Test-Path $log) { Write-Host '---- its log'; Get-Content $log -Tail 20 }
        $null = Invoke-Service @('uninstall')
        if (Get-Service $service -ErrorAction SilentlyContinue) {
            & "$env:SystemRoot\System32\sc.exe" stop $service | Out-Null
            & "$env:SystemRoot\System32\sc.exe" delete $service | Out-Null
        }
    }
    $null = Invoke-Collector $userData @('stop')
    Start-Sleep -Seconds 1
    if ($ownFolder) {
        foreach ($path in $ownFolder, "$ownFolder.new", "$ownFolder.old") {
            Remove-Item $path -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
    Remove-Item $data, $userData -Recurse -Force -ErrorAction SilentlyContinue
    # Windows makes a profile for the account when it starts. One that still loads goes later.
    if ($service) {
        Get-CimInstance Win32_UserProfile -ErrorAction SilentlyContinue |
            Where-Object { $_.LocalPath -and (Split-Path $_.LocalPath -Leaf) -eq $service } |
            Remove-CimInstance -ErrorAction SilentlyContinue
    }
}
if ($failures) { Write-Host "$failures failed"; exit 1 }
Write-Host 'all well'
