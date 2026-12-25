# Tries a finished setup: installs a test copy in a temporary folder, upgrades it while its programs
# run and hooks come in, silently and through its pages, and removes it. Shows no window, as the pages
# are on a desktop of their own, and leaves the installed copy, the user's home folder and the agents'
# settings alone.
#
#   powershell -ExecutionPolicy Bypass -File packaging\windows\check-setup.ps1 <setup> <Qt folder>
#
# The Qt folder, such as $QT_ROOT\6.10.3\msvc2022_64, is only for the plugin that shows no window.

param(
    [Parameter(Mandatory)] [string]$Setup,
    [Parameter(Mandatory)] [string]$Qt
)

$ErrorActionPreference = 'Stop'
$Setup = (Resolve-Path $Setup).Path
$base = Join-Path ([IO.Path]::GetTempPath()) ('highraven-setup-' + [Guid]::NewGuid().ToString('N').Substring(0, 8))
$folder = Join-Path $base 'High Raven' # with a space, as a user could choose
$userHome = Join-Path $base 'home'
$data = Join-Path $userHome '.highraven'
$claude = Join-Path $userHome '.claude'
$key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\High Raven (test)'
# Windows finds the start menu by the home folder, when it is there.
$programs = Join-Path $userHome 'AppData\Roaming\Microsoft\Windows\Start Menu\Programs'
$menu = Join-Path $programs 'High Raven (test)'
$kept = @{}
$failures = 0

function Test-That([string]$What, [bool]$Is) {
    if ($Is) { Write-Host "ok      $What"; return }
    Write-Host "FAILED  $What"
    $script:failures++
}

# Waits for it, and gives the exit code.
function Invoke-Program([string]$Program, [string]$Arguments) {
    $process = Start-Process $Program -ArgumentList $Arguments -PassThru -WindowStyle Hidden
    $null = $process.Handle # or the exit code is lost
    if (-not $process.WaitForExit(180000)) { throw "$Program does not end" }
    return $process.ExitCode
}

function Wait-Until([scriptblock]$Condition, [int]$Seconds = 30) {
    $until = (Get-Date).AddSeconds($Seconds)
    while ((Get-Date) -lt $until) {
        if (& $Condition) { return $true }
        Start-Sleep -Milliseconds 200
    }
    return $false
}

# The programs that run from the test copy, and no others.
function Get-Running {
    Get-Process highraven* -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -and $_.Path.StartsWith("$folder\") -and $_.Name -ne 'highraven-hook' }
}

function Get-RunningNames { (Get-Running | ForEach-Object Name | Sort-Object -Unique) -join ' ' }

function Install-Copy { Invoke-Program $Setup "/S /TEST /D=$folder" }

function Get-Settings { Get-Content (Join-Path $claude 'settings.json') -Raw }

# A desktop that is never shown. Windows takes messages only from a thread on the same one.
Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

public sealed class HiddenDesktop
{
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct StartupInfo
    {
        public int size; public string reserved, desktop, title;
        public int x, y, width, height, columns, rows, fill, flags;
        public short show, reservedSize; public IntPtr reservedData, input, output, error;
    }
    [StructLayout(LayoutKind.Sequential)]
    struct ProcessInfo { public IntPtr process, thread; public int processId, threadId; }
    delegate bool Visit(IntPtr window, IntPtr data);

    [DllImport("user32", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr CreateDesktop(string name, IntPtr device, IntPtr mode, int flags, uint access, IntPtr security);
    [DllImport("user32", SetLastError = true)] static extern bool SetThreadDesktop(IntPtr desktop);
    [DllImport("user32")] static extern bool EnumDesktopWindows(IntPtr desktop, Visit visit, IntPtr data);
    [DllImport("user32")] static extern bool EnumChildWindows(IntPtr window, Visit visit, IntPtr data);
    [DllImport("user32")] static extern int GetWindowThreadProcessId(IntPtr window, out int process);
    [DllImport("user32")] static extern IntPtr GetDlgItem(IntPtr window, int id);
    [DllImport("user32")] static extern bool IsWindowEnabled(IntPtr window);
    [DllImport("user32")] static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32", CharSet = CharSet.Unicode)]
    static extern int GetWindowText(IntPtr window, StringBuilder text, int size);
    [DllImport("user32", CharSet = CharSet.Unicode)]
    static extern IntPtr SendMessageTimeout(IntPtr window, int message, IntPtr first, IntPtr second, int flags, int ms, out IntPtr answer);
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool CreateProcess(string program, StringBuilder line, IntPtr a, IntPtr b, bool inherit, int flags, IntPtr environment, string folder, ref StartupInfo start, out ProcessInfo started);
    [DllImport("kernel32")] static extern bool CloseHandle(IntPtr handle);

    readonly string name = "highraven-check-" + Guid.NewGuid().ToString("N");
    readonly IntPtr desktop;

    public HiddenDesktop()
    {
        desktop = CreateDesktop(name, IntPtr.Zero, IntPtr.Zero, 0, 0x10000000, IntPtr.Zero);
        if (desktop == IntPtr.Zero) throw new Win32Exception();
    }

    public Process Start(string line)
    {
        var start = new StartupInfo { desktop = name };
        start.size = Marshal.SizeOf(start);
        ProcessInfo started;
        if (!CreateProcess(null, new StringBuilder(line), IntPtr.Zero, IntPtr.Zero, false, 0, IntPtr.Zero, null, ref start, out started))
            throw new Win32Exception();
        var process = Process.GetProcessById(started.processId);
        CloseHandle(started.process);
        CloseHandle(started.thread);
        return process;
    }

    // Presses the button that goes on, when it can be pressed and is not yet `last`. Says what it was.
    public string GoOn(Process setup, string last)
    {
        return On(setup, window => {
            var button = GetDlgItem(window, 1);
            var text = Text(button);
            if (text != last && IsWindowEnabled(button)) Send(window, 0x111, 1, button); // WM_COMMAND
            return text;
        });
    }

    // The box with this text: 1 is ticked, 0 is not, -1 is not there.
    public int Box(Process setup, string text) { return On(setup, window => (int)Send(FindBox(window, text), 0xF0, 0, IntPtr.Zero), -1); }
    public void Untick(Process setup, string text) { On(setup, window => (int)Send(FindBox(window, text), 0xF1, 0, IntPtr.Zero), -1); }

    static IntPtr FindBox(IntPtr window, string text)
    {
        var found = IntPtr.Zero;
        EnumChildWindows(window, (child, data) => {
            if (Text(child) == text && IsWindowVisible(child)) found = child;
            return found == IntPtr.Zero;
        }, IntPtr.Zero);
        if (found == IntPtr.Zero) throw new InvalidOperationException("no box: " + text);
        return found;
    }

    static string Text(IntPtr window)
    {
        var text = new StringBuilder(200);
        GetWindowText(window, text, text.Capacity);
        return text.ToString().Replace("&", "");
    }

    static IntPtr Send(IntPtr window, int message, int first, IntPtr second)
    {
        IntPtr answer;
        SendMessageTimeout(window, message, (IntPtr)first, second, 0, 10000, out answer);
        return answer;
    }

    T On<T>(Process setup, Func<IntPtr, T> act, T none = default(T))
    {
        T result = none;
        Exception failure = null;
        var thread = new Thread(() => {
            try {
                if (!SetThreadDesktop(desktop)) throw new Win32Exception();
                var found = IntPtr.Zero;
                EnumDesktopWindows(desktop, (window, data) => {
                    int owner;
                    GetWindowThreadProcessId(window, out owner);
                    if (owner == setup.Id && IsWindowVisible(window) && GetDlgItem(window, 1) != IntPtr.Zero) found = window;
                    return true;
                }, IntPtr.Zero);
                if (found != IntPtr.Zero) result = act(found);
            } catch (Exception e) { failure = e; }
        });
        thread.Start();
        thread.Join();
        if (failure != null) throw failure;
        return result;
    }
}
'@

# An upgrade through the pages, up to the last one, which it leaves open.
function Start-Upgrade([HiddenDesktop]$Desktop) {
    $pages = $Desktop.Start("`"$Setup`" /TEST /D=$folder")
    if (-not (Wait-Until { $Desktop.GoOn($pages, 'Finish') -eq 'Finish' } 120)) {
        Stop-Process -Id $pages.Id -Force
        throw 'the setup does not come to its last page'
    }
    return $pages
}

# The app runs the headless one, which keeps the sessions.
$all = 'highraven highraven-collector highraven-collector-tray'
$withoutWindow = 'highraven-collector highraven-collector-tray'
$environment = @{
    USERPROFILE = $userHome; HIGHRAVEN_NO_SYSTEM = '1'; QT_QPA_PLATFORM = 'offscreen'
    QT_QPA_PLATFORM_PLUGIN_PATH = (Join-Path $Qt 'plugins\platforms')
    QT_PLUGIN_PATH = $null; CLAUDECODE = $null
    # Or PowerShell writes it to the current folder, when the home folder is a new one.
    PSModuleAnalysisCachePath = (Join-Path $base 'modules')
    # As on a computer with no Qt and no compiler.
    PATH = "$env:SystemRoot\System32;$env:SystemRoot;$env:SystemRoot\System32\WindowsPowerShell\v1.0"
}
try {
    if (Test-Path $key) { throw "a test copy is installed already: see $key" }
    $null = New-Item -ItemType Directory $claude, $programs, (Join-Path $data 'collector') -Force
    '{"model": "some-model"}' | Set-Content (Join-Path $claude 'settings.json') -Encoding ascii
    '{"listen": "127.0.0.1", "port": 0}' |
        Set-Content (Join-Path $data 'collector\config.json') -Encoding ascii
    foreach ($name in $environment.Keys) {
        $kept[$name] = [Environment]::GetEnvironmentVariable($name)
        [Environment]::SetEnvironmentVariable($name, $environment[$name])
    }
    $collector = Join-Path $folder 'highraven-collector.exe'
    $hook = Join-Path $folder 'highraven-hook.exe'

    # ---- A first install
    Test-That 'installs' ((Install-Copy) -eq 0)
    foreach ($name in 'highraven', 'highraven-collector-tray', 'highraven-collector', 'highraven-hook') {
        Test-That "$name starts" ((Invoke-Program (Join-Path $folder "$name.exe") '--version') -eq 0)
    }
    foreach ($file in 'platforms\qwindows.dll', 'styles\qmodernwindowsstyle.dll',
        'tls\qschannelbackend.dll', 'sqldrivers\qsqlite.dll', 'imageformats\qsvg.dll',
        'vcruntime140.dll', 'LICENSE') {
        Test-That "has $file" (Test-Path (Join-Path $folder $file))
    }
    Test-That 'is on the list of installed programs' ((Get-ItemProperty $key).InstallLocation -eq $folder)
    Test-That 'is in the start menu' (@(Get-ChildItem $menu -ErrorAction SilentlyContinue).Count -eq 2)
    Test-That 'starts nothing when nobody is asked' (-not (Get-Running))

    # ---- In use
    Test-That 'installs the hooks' ((Invoke-Program $collector "install --dir `"$claude`"") -eq 0)
    Test-That 'writes the skill' ((Invoke-Program $collector "skill --dir `"$claude`"") -eq 0)
    # A collector that runs when the app starts for the first time becomes this computer's primary
    # (docs/one-app.md, "From the two apps of today"), and the app keeps it running.
    Start-Process $collector -ArgumentList 'run storing' -WindowStyle Hidden
    Test-That 'the collector runs' (Wait-Until { (Invoke-Program $collector 'status storing') -eq 0 })
    foreach ($name in 'highraven', 'highraven-collector-tray') {
        Start-Process (Join-Path $folder "$name.exe") -WindowStyle Hidden
    }
    Test-That 'everything runs' (Wait-Until { (Invoke-Program $collector 'status watching') -eq 0 })
    $config = Join-Path $data 'collector\config.json'
    Test-That 'the app keeps the collector as the primary' (Wait-Until { (Get-Content $config -Raw) -match '"role": "primary"' })
    Test-That 'it finds itself as the collector to send to' (Wait-Until { (& $collector status watching) -match 'reached, followed' })
    'mine' | Set-Content (Join-Path $folder 'mine.txt')
    'old' | Set-Content (Join-Path $folder 'highraven-hook.old')

    # ---- An upgrade, while hooks come in
    $before = (Get-Running).Id
    $hooks = Start-Job -ArgumentList $hook, $environment {
        param($Hook, $Environment)
        foreach ($name in $Environment.Keys) { [Environment]::SetEnvironmentVariable($name, $Environment[$name]) }
        $runs = 0; $errors = 0; $reason = ''
        while ($true) {
            $runs++
            try {
                $sent = '{"hook_event_name":"UserPromptSubmit","session_id":"check","cwd":"C:\\","prompt":"x"}'
                # PowerShell waits for a program without a console only when it reads its output.
                $said = $sent | & $Hook --agent claude | Out-String
                if ($said) { $errors++; $reason = "it wrote: $said" }
                if ($LASTEXITCODE -ne 0) { $errors++; $reason = "exit code $LASTEXITCODE" }
            } catch { $errors++; $reason = "$_" }
            [pscustomobject]@{ Runs = $runs; Errors = $errors; Reason = $reason }
        }
    }
    $null = Wait-Until { (Receive-Job $hooks -Keep | Select-Object -Last 1).Runs -gt 3 }
    $code = Install-Copy
    $null = Wait-Until { (Get-RunningNames) -eq $all }
    Start-Sleep -Seconds 1
    Stop-Job $hooks
    $counted = Receive-Job $hooks | Select-Object -Last 1
    Remove-Job $hooks
    Test-That 'upgrades while everything runs' ($code -eq 0)
    Test-That 'the hook is there' (Test-Path $hook)
    Test-That "starts it all again: $(Get-RunningNames)" ((Get-RunningNames) -eq $all)
    Test-That 'as new processes' (-not (Get-Running | Where-Object { $before -contains $_.Id }))
    Test-That "hooks went on: $($counted.Runs) runs, $($counted.Errors) failed $($counted.Reason)" ($counted.Runs -gt 5 -and $counted.Errors -eq 0)
    # The file "started" is the hook's own note of when it last started the collector.
    Test-That 'the spool is emptied' (Wait-Until {
            -not (Get-ChildItem (Join-Path $data 'spool') -File -ErrorAction SilentlyContinue | Where-Object Name -ne 'started')
        })
    Test-That 'nothing old is left' (-not (Test-Path (Join-Path $folder 'highraven-hook.old')))
    Test-That "the user's file stays" (Test-Path (Join-Path $folder 'mine.txt'))

    # ---- Upgrades through the pages: the window waits for the last one
    $desktop = New-Object HiddenDesktop
    $box = 'Start High Raven'
    $pages = Start-Upgrade $desktop
    Test-That 'with pages, the collector starts at once' (Wait-Until { (Get-RunningNames) -match $withoutWindow })
    Start-Sleep -Seconds 2 # for a window that should not come
    Test-That "and the window waits for the last page: $(Get-RunningNames)" ((Get-RunningNames) -eq $withoutWindow)
    Test-That 'whose box is ticked' ($desktop.Box($pages, $box) -eq 1)
    $desktop.Untick($pages, $box)
    $null = $desktop.GoOn($pages, '')
    Test-That 'it ends' ($pages.WaitForExit(30000))
    Start-Sleep -Seconds 2
    Test-That 'without the tick the window stays closed' ((Get-RunningNames) -eq $withoutWindow)
    $pages = Start-Upgrade $desktop
    $null = $desktop.GoOn($pages, '')
    Test-That 'with it the window opens' ($pages.WaitForExit(30000) -and (Wait-Until { (Get-RunningNames) -eq $all }))
    Test-That 'and each program runs once' (Wait-Until { @(Get-Running).Count -eq 3 })

    # ---- An upgrade that cannot be
    $busy = [IO.File]::Open((Join-Path $folder 'Qt6Core.dll'), 'Open', 'Read', 'Read')
    $code = Install-Copy
    $busy.Close()
    Test-That "gives up when a file stays in use (exit code $code)" ($code -eq 3)
    Test-That 'and starts again what it stopped' (Wait-Until { (Get-RunningNames) -eq $all })

    # ---- From before 0.6.0, with Reporter and its app (docs/one-app.md, "From before 0.6.0"). Copies
    # of today's programs stand in for the old ones: the setup stops either with the same command.
    function Stop-Everything {
        $null = Invoke-Program (Join-Path $folder 'highraven.exe') 'quit'
        $null = Invoke-Program $collector 'stop'
        Wait-Until { -not (Get-Running) }
    }
    $oldReporter = Join-Path $folder 'highraven-reporter.exe'
    $oldTray = Join-Path $folder 'highraven-reporter-tray.exe'
    $newTray = Join-Path $folder 'highraven-collector-tray.exe'
    $oldLink = Join-Path $menu 'High Raven Reporter.lnk'
    Test-That 'from 0.5.0: nothing runs' (Stop-Everything)
    Copy-Item $collector $oldReporter
    Move-Item $newTray $oldTray
    'a shortcut' | Set-Content $oldLink
    Start-Process $oldTray -WindowStyle Hidden
    Test-That "from 0.5.0: Reporter's app runs" (Wait-Until { (Invoke-Program $oldReporter 'status watching') -eq 0 })
    Test-That 'from 0.5.0: upgrades' ((Install-Copy) -eq 0)
    Test-That "from 0.5.0: today's app runs in its place: $(Get-RunningNames)" (Wait-Until { (Get-RunningNames) -eq $withoutWindow })
    Test-That 'the old programs are gone' (-not (Test-Path $oldReporter) -and -not (Test-Path $oldTray))
    Test-That 'with their entry in the start menu' (-not (Test-Path $oldLink))
    Test-That 'and it goes on with what it had' (Wait-Until { (& $collector status watching) -match 'reached, followed' })

    # The folder and the hooks of before, as a version that is not started leaves them.
    Test-That 'the old folder: nothing runs' (Stop-Everything)
    Move-Item (Join-Path $data 'watcher') (Join-Path $data 'reporter')
    $hooksNow = Get-Settings
    $hooksNow.Replace('highraven-hook', 'elsewhere/highraven-hook') |
        Set-Content (Join-Path $claude 'settings.json') -Encoding ascii
    Test-That 'renews' ((Invoke-Program $collector 'renew') -eq 0)
    Test-That 'the folder is moved' ((Test-Path (Join-Path $data 'watcher\collectors.json')) -and -not (Test-Path (Join-Path $data 'reporter')))
    Test-That 'the hooks name the program that is there' ((Get-Settings) -notmatch 'elsewhere' -and (Get-Settings) -match 'highraven-hook')

    # ---- From 0.4.0, whose collector had an app of its own that ran, while Reporter ran without its
    # app (docs/one-app.md, "From the two apps of today").
    $identity = Join-Path $data 'collector\identity.pem'
    $keyHash = (Get-FileHash $identity).Hash
    '{"listen": "127.0.0.1", "port": 0}' | Set-Content $config -Encoding ascii # no role yet
    Copy-Item $collector $oldReporter
    Copy-Item $collector $newTray -Force # stands in for the collector's own app
    Start-Process $newTray -ArgumentList 'run storing' -WindowStyle Hidden
    Test-That "0.4.0: the collector's app runs" (Wait-Until { (Invoke-Program $collector 'status storing') -eq 0 })
    Start-Process $oldReporter -ArgumentList 'run watching' -WindowStyle Hidden
    Test-That '0.4.0: and Reporter' (Wait-Until { (Invoke-Program $collector 'status watching') -eq 0 })
    Test-That 'from 0.4.0: upgrades' ((Install-Copy) -eq 0)
    Test-That "from 0.4.0: today's app runs in place of both: $(Get-RunningNames)" (Wait-Until { (Get-RunningNames) -eq $withoutWindow })
    Test-That 'this computer is the primary' (Wait-Until { (Get-Content $config -Raw) -match '"role": "primary"' })
    Test-That 'with the same key' ((Get-FileHash $identity).Hash -eq $keyHash)
    Test-That 'and is found' (Wait-Until { (& $collector status watching) -match 'reached, followed' })

    # ---- Removing
    $null = Wait-Until { (Invoke-Program $collector 'status watching') -eq 0 }
    $null = Invoke-Program (Join-Path $folder 'uninstall.exe') '/S /TEST'
    Test-That 'removes its files' (Wait-Until { -not (Test-Path (Join-Path $folder 'uninstall.exe')) } 60)
    $left = (Get-ChildItem $folder -Recurse -ErrorAction SilentlyContinue | ForEach-Object Name) -join ' '
    Test-That "and only its own: $left" ($left -eq 'mine.txt')
    Test-That 'stops everything' (-not (Get-Running))
    Test-That 'takes the hooks out' ((Get-Settings) -notmatch 'highraven')
    Test-That 'and leaves the rest of the settings' ((Get-Settings) -match 'some-model')
    foreach ($name in 'highraven-summary', 'highraven-progress', 'highraven-open') {
        Test-That "takes the skill $name out" (-not (Test-Path (Join-Path $claude "skills\$name\SKILL.md")))
    }
    Test-That 'is off the list of installed programs' (-not (Test-Path $key))
    Test-That 'is out of the start menu' (-not (Test-Path $menu))
    Test-That 'leaves the data' (Test-Path (Join-Path $data 'collector\collector.db'))
}
finally {
    foreach ($process in @(Get-Running)) { Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue }
    foreach ($name in $kept.Keys) { [Environment]::SetEnvironmentVariable($name, $kept[$name]) }
    if (Test-Path $key) { Remove-Item $key -Recurse }
    Start-Sleep -Milliseconds 500
    Remove-Item $base -Recurse -Force -ErrorAction SilentlyContinue
}
if ($failures) { Write-Host "$failures failed"; exit 1 }
Write-Host 'all well'
