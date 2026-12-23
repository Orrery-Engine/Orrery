# Runs orrery-hub as somebody would, on copies of samples/minimal. tools/dev.ps1 test cli runs it, after a build.
# A hub's token is never printed, so a failed check says what was wrong without showing what it read.

$ErrorActionPreference = 'Stop'
# Invoke-WebRequest's progress bar slows it down.
$ProgressPreference = 'SilentlyContinue'

$program = "$PSScriptRoot\..\build\dev\orrery-hub.exe"
$sample = "$PSScriptRoot\..\samples\minimal"
$scratch = Join-Path ([IO.Path]::GetTempPath()) "orrery cli $PID"
$started = [Collections.Generic.List[object]]::new()
$check = 'setting up'

function Confirm-That($condition, $failure) {
    if (-not $condition) { throw $failure }
}

function Wait-Until([scriptblock]$condition, $failure) {
    $deadline = (Get-Date).AddSeconds(20)
    while (-not (& $condition)) {
        Confirm-That ((Get-Date) -lt $deadline) $failure
        Start-Sleep -Milliseconds 20
    }
}

# A folder name no single code page can spell, so a program that reads argv in the machine's code page misses it.
function New-Workspace($name) {
    $workspace = Join-Path $scratch "$name Caf$([char]0xE9) $([char]0x706F)"
    Copy-Item -LiteralPath $sample -Destination $workspace -Recurse
    $workspace
}

function Start-Hub($workspace) {
    $log = Join-Path $scratch "hub $($started.Count)"
    $hub = Start-Process $program -ArgumentList "`"$workspace`"" -PassThru -WindowStyle Hidden `
        -RedirectStandardOutput "$log.out" -RedirectStandardError "$log.err"
    # ExitCode reads as nothing later unless the handle was taken while the process ran.
    $null = $hub.Handle
    $started.Add($hub)
    $hub | Add-Member -PassThru -NotePropertyName log -NotePropertyValue $log
}

function Read-Said($hub) {
    "$(Get-Content -LiteralPath "$($hub.log).out" -Raw)$(Get-Content -LiteralPath "$($hub.log).err" -Raw)"
}

# Nothing when there's no hub.json or it can't be read just now. The parser's own error would quote the file.
function Read-Address($workspace) {
    try { Get-Content -LiteralPath "$workspace\.orrery\hub.json" -Raw -Encoding UTF8 | ConvertFrom-Json } catch { $null }
}

function Wait-Address($hub, $workspace) {
    Wait-Until { $hub.HasExited -or (Read-Address $workspace).pid -eq $hub.Id } "hub.json never named the hub that was started"
    Confirm-That (-not $hub.HasExited) "the hub ended with code $($hub.ExitCode): $(Read-Said $hub)"
    Read-Address $workspace
}

function Confirm-Refused($hub, $words) {
    Confirm-That ($hub.WaitForExit(20000)) "a hub that should have been refused was still running"
    Confirm-That ($hub.ExitCode -eq 2) "it ended with code $($hub.ExitCode) and not 2: $(Read-Said $hub)"
    Confirm-That ((Read-Said $hub).Contains($words)) "it didn't say '$words' but: $(Read-Said $hub)"
}

function Send-Status($address, $headers) {
    Invoke-WebRequest -UseBasicParsing -Method Post -Uri "http://127.0.0.1:$($address.port)/rpc" -Headers $headers `
        -ContentType 'application/json' -Body '{"jsonrpc":"2.0","id":1,"method":"status","params":{"maker":"cli"}}'
}

function Confirm-Answers($address) {
    $answer = (Send-Status $address @{ Authorization = "Bearer $($address.token)" }).Content | ConvertFrom-Json
    Confirm-That ($null -ne $answer.result.seq) "status didn't come back with a seq"
}

function Stop-Outright($hub) {
    $hub.Kill()
    Confirm-That ($hub.WaitForExit(20000)) "a killed hub didn't end"
}

# Holds the lock the way a hub does, until it's closed.
function Lock-Workspace($workspace) {
    $null = New-Item -ItemType Directory -Force -Path "$workspace\.orrery"
    [IO.File]::Open("$workspace\.orrery\lock", 'OpenOrCreate', 'ReadWrite', 'None')
}

# Ctrl+C (0) or Ctrl+Break (1), twice over, to everything on a hub's console. Another process has to send it, as it
# leaves its own console to join that one.
function Send-Key($hub, $kind) {
    $send = @"
Add-Type -TypeDefinition @'
using System.Runtime.InteropServices;
public static class Keys {
    delegate bool Handler(uint kind);
    static Handler ignore = kind => true;
    [DllImport("kernel32.dll")] static extern bool FreeConsole();
    [DllImport("kernel32.dll")] static extern bool AttachConsole(uint process);
    [DllImport("kernel32.dll")] static extern bool SetConsoleCtrlHandler(Handler handler, bool add);
    [DllImport("kernel32.dll")] static extern bool GenerateConsoleCtrlEvent(uint kind, uint group);
    public static void Send(uint process, uint kind) {
        FreeConsole();
        if (!AttachConsole(process)) return;
        SetConsoleCtrlHandler(ignore, true);
        GenerateConsoleCtrlEvent(kind, 0);
        GenerateConsoleCtrlEvent(kind, 0);
        System.Threading.Thread.Sleep(200);
    }
}
'@
[Keys]::Send($($hub.Id), $kind)
"@
    $encoded = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($send))
    $sender = Start-Process (Get-Process -Id $PID).Path -ArgumentList "-NoProfile -EncodedCommand $encoded" -PassThru -WindowStyle Hidden
    $started.Add($sender)
    Confirm-That ($sender.WaitForExit(20000)) "the process sending the key didn't end"
}

try {
    $null = New-Item -ItemType Directory -Path $scratch

    $check = '1, a hub starts and says where it is'
    $workspace = New-Workspace 'one'
    $first = Start-Hub $workspace
    $address = Wait-Address $first $workspace
    Confirm-That ($address.port -gt 0 -and $address.port -le 65535) "hub.json's port is $($address.port)"
    Confirm-That ($address.token -cmatch '^[0-9a-f]{32}$') "hub.json's token isn't 32 characters of hex"
    Confirm-Answers $address
    $status = 0
    try { $null = Send-Status $address @{} } catch { $status = [int]$_.Exception.Response.StatusCode }
    Confirm-That ($status -eq 401) "a request without the token got $status and not 401"
    Confirm-That (-not (Read-Said $first).Contains($address.token)) "the hub printed its token"

    $check = '2, a second hub is refused'
    # Stands for a file the first hub is about to swap in, which a hub without the lock mustn't sweep away.
    $temporary = "$workspace\project.json.tmp"
    Set-Content -LiteralPath $temporary 'half'
    Confirm-Refused (Start-Hub $workspace) "a hub is already running here (process $($first.Id))"
    Confirm-That (Test-Path -LiteralPath $temporary) "the refused hub deleted the first one's temporary file"
    Confirm-That ((Read-Address $workspace).token -ceq $address.token) "the refused hub changed hub.json"
    Confirm-Answers $address

    $check = '2, a hub waits for whatever else has the project'
    $workspace = New-Workspace 'held'
    $lock = Lock-Workspace $workspace
    # Names a process that has ended, so it's no hub.
    Set-Content -LiteralPath "$workspace\.orrery\hub.json" "{`"pid`": $($started[1].Id), `"port`": 1, `"token`": `"$('0' * 32)`"}"
    try {
        $since = Get-Date
        $refused = Start-Hub $workspace
        Confirm-Refused $refused 'Something else has the project'
        $waited = ($refused.ExitTime - $since).TotalSeconds
        Confirm-That ($waited -gt 1.5) "it gave up after $waited s"
        $patient = Start-Hub $workspace
        Start-Sleep -Milliseconds 500
        Confirm-That (-not $patient.HasExited) "it didn't wait: $(Read-Said $patient)"
    } finally {
        $lock.Close()
    }
    Confirm-Answers (Wait-Address $patient $workspace)

    $check = '3, five hubs started together leave one'
    # Once as fast as they can be started, and once all waiting on a lock that's then let go.
    foreach ($gated in $false, $true) {
        $workspace = New-Workspace "five $gated"
        $lock = if ($gated) { Lock-Workspace $workspace }
        $five = foreach ($each in 1..5) { Start-Hub $workspace }
        if ($lock) {
            Start-Sleep -Milliseconds 300
            $lock.Close()
        }
        Wait-Until { @($five | Where-Object { -not $_.HasExited }).Count -le 1 } "more than one of the five went on running"
        $running = @($five | Where-Object { -not $_.HasExited })
        Confirm-That ($running.Count -eq 1) "all five ended: $($five | ForEach-Object { Read-Said $_ })"
        $winner = $running[0]
        foreach ($each in $five) {
            if ($each.Id -ne $winner.Id) { Confirm-Refused $each "a hub is already running here (process $($winner.Id))" }
        }
        Confirm-Answers (Wait-Address $winner $workspace)
    }

    $check = '4, a hub starts over what a killed one left'
    $old = Read-Address $workspace
    Stop-Outright $winner
    Confirm-That (Test-Path -LiteralPath "$workspace\.orrery\hub.json") "the killed hub left no hub.json to start over"
    $temporary = "$workspace\project.json.tmp"
    Set-Content -LiteralPath $temporary 'half'
    $next = Start-Hub $workspace
    $address = Wait-Address $next $workspace
    Confirm-Answers $address
    Confirm-That ($address.token -cne $old.token) "the new hub has the old token"
    Confirm-That (-not (Test-Path -LiteralPath $temporary)) "the temporary file a killed write left is still there"

    $check = '4, the left hub.json names another live process'
    Stop-Outright $next
    $address.pid = $PID
    [IO.File]::WriteAllText("$workspace\.orrery\hub.json", ($address | ConvertTo-Json))
    $next = Start-Hub $workspace
    Confirm-Answers (Wait-Address $next $workspace)

    $check = '4, a hub that fails to start leaves no old hub.json'
    Stop-Outright $next
    # A folder where hub.json is written first, so the write fails.
    $null = New-Item -ItemType Directory -Path "$workspace\.orrery\hub.json.tmp"
    $failed = Start-Hub $workspace
    Confirm-That ($failed.WaitForExit(20000)) "a hub that couldn't write hub.json went on running"
    Confirm-That ($failed.ExitCode -eq 1) "it ended with code $($failed.ExitCode) and not 1: $(Read-Said $failed)"
    Confirm-That (-not (Test-Path -LiteralPath "$workspace\.orrery\hub.json")) "the old hub.json is still there"

    # A shell can start this script with Ctrl+C switched off, as Git Bash does, and every process it starts would inherit
    # that. This switches it back on for the hubs started from here.
    $console = Add-Type -PassThru -Namespace Orrery -Name Console -MemberDefinition `
        '[DllImport("kernel32.dll")] public static extern bool SetConsoleCtrlHandler(System.IntPtr handler, bool add);'
    Confirm-That ($console::SetConsoleCtrlHandler([IntPtr]::Zero, $false)) "Ctrl+C couldn't be switched on"

    foreach ($kind in 0, 1) {
        $check = "5, $(('Ctrl+C', 'Ctrl+Break')[$kind]) stops the hub"
        $workspace = New-Workspace "key $kind"
        $hub = Start-Hub $workspace
        $null = Wait-Address $hub $workspace
        Send-Key $hub $kind
        Confirm-That ($hub.WaitForExit(20000)) "the hub went on running"
        Confirm-That ($hub.ExitCode -eq 0) "it ended with code $($hub.ExitCode) and not 0: $(Read-Said $hub)"
        Confirm-That (-not (Test-Path -LiteralPath "$workspace\.orrery\hub.json")) "hub.json is still there"
    }

    Write-Host 'cli: every check passed'
    exit 0
} catch {
    Write-Host "cli failed at check $check. $("$_" -replace '[0-9a-f]{32}', '<token>')" -ForegroundColor Red
    exit 1
} finally {
    foreach ($each in $started) {
        if (-not $each.HasExited) {
            $each.Kill()
            $null = $each.WaitForExit(20000)
        }
    }
    Remove-Item -LiteralPath $scratch -Recurse -Force -ErrorAction SilentlyContinue
}
