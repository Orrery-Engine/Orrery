# Runs orrery-hub and orrery as somebody would, on copies of samples/minimal. tools/dev.ps1 test cli runs it, after a build.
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
    # A hub waits 10 s for the claim before it gives up, and it has to start first.
    Confirm-That ($hub.WaitForExit(30000)) "a hub that should have been refused was still running"
    Confirm-That ($hub.ExitCode -eq 2) "it ended with code $($hub.ExitCode) and not 2: $(Read-Said $hub)"
    Confirm-That ((Read-Said $hub).Contains($words)) "it didn't say '$words' but: $(Read-Said $hub)"
}

function Send-Status($address, $headers) {
    Invoke-WebRequest -UseBasicParsing -Method Post -Uri "http://127.0.0.1:$($address.port)/rpc" -Headers $headers `
        -ContentType 'application/json' -Body '{"jsonrpc":"2.0","id":1,"method":"status","params":{"maker":"cli"}}'
}

# The object as the hub itself holds it, asked without going through orrery.
function Get-Held($address, $object) {
    $body = "{`"jsonrpc`":`"2.0`",`"id`":1,`"method`":`"object.get`",`"params`":{`"maker`":`"cli`",`"id`":`"$object`"}}"
    $reply = Invoke-WebRequest -UseBasicParsing -Method Post -Uri "http://127.0.0.1:$($address.port)/rpc" `
        -Headers @{ Authorization = "Bearer $($address.token)" } -ContentType 'application/json' -Body $body
    ($reply.Content | ConvertFrom-Json).result
}

function Confirm-Answer($address) {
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

# Builds the program that sends Ctrl+C (0) or Ctrl+Break (1), twice over, to everything on a hub's console. Another
# process has to send it, as it leaves its own console to join that one. It's a program and not a second PowerShell, which
# on a busy machine could take over 20 s to start and compile before it sent anything. csc.exe comes with Windows.
function Build-Sender {
    Set-Content -LiteralPath "$scratch\keys.cs" @'
using System.Runtime.InteropServices;
static class Keys {
    delegate bool Handler(uint kind);
    static Handler ignore = kind => true;
    [DllImport("kernel32.dll")] static extern bool FreeConsole();
    [DllImport("kernel32.dll")] static extern bool AttachConsole(uint process);
    [DllImport("kernel32.dll")] static extern bool SetConsoleCtrlHandler(Handler handler, bool add);
    [DllImport("kernel32.dll")] static extern bool GenerateConsoleCtrlEvent(uint kind, uint group);
    static int Main(string[] arguments) {
        FreeConsole();
        if (!AttachConsole(uint.Parse(arguments[0]))) return 1;
        SetConsoleCtrlHandler(ignore, true);
        uint kind = uint.Parse(arguments[1]);
        if (!GenerateConsoleCtrlEvent(kind, 0) || !GenerateConsoleCtrlEvent(kind, 0)) return 1;
        System.Threading.Thread.Sleep(200);
        return 0;
    }
}
'@
    $compiled = & "$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo "/out:$scratch\keys.exe" "$scratch\keys.cs"
    Confirm-That ($LASTEXITCODE -eq 0) "the program that sends the key didn't compile: $compiled"
    "$scratch\keys.exe"
}

function Send-Key($program, $hub, $kind) {
    $sending = Start-Process $program -ArgumentList $hub.Id, $kind -PassThru -WindowStyle Hidden
    # As in Start-Hub, so that ExitCode can be read.
    $null = $sending.Handle
    $started.Add($sending)
    Confirm-That ($sending.WaitForExit(20000)) "the process sending the key didn't end"
    Confirm-That ($sending.ExitCode -eq 0) "the key wasn't sent: the program sending it ended with code $($sending.ExitCode)"
}

# ---- orrery, the command line ----

$orrery = "$PSScriptRoot\..\build\dev\orrery.exe"
$door = 'e_ddykaf3a78p6'
$lamp = 'e_kk91haf11gg0'
# Outside plain English, and no single code page spells it.
$foreign = "Zo$([char]0xEB) $([char]0x706F)"

# ProcessStartInfo takes one line, which the program splits again by the C runtime's rules.
function Format-Argument($argument) {
    '"' + ($argument -replace '(\\*)"', '$1$1\"' -replace '(\\+)$', '$1$1') + '"'
}

# Starts it in a folder, with ORRERY_MAKER set to $maker or not set at all.
function Start-Orrery($folder, [string[]]$arguments, $maker) {
    $start = [Diagnostics.ProcessStartInfo]::new($orrery)
    $start.Arguments = @($arguments | ForEach-Object { Format-Argument $_ }) -join ' '
    $start.WorkingDirectory = $folder
    # It shares this console. A new one for each cost up to a second, and the writes meant to start together didn't.
    $start.UseShellExecute = $false
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    $start.StandardOutputEncoding = [Text.UTF8Encoding]::new()
    $start.StandardErrorEncoding = [Text.UTF8Encoding]::new()
    $start.EnvironmentVariables.Remove('ORRERY_MAKER')
    if ($maker) { $start.EnvironmentVariables['ORRERY_MAKER'] = $maker }
    $process = [Diagnostics.Process]::Start($start)
    $started.Add($process)
    $process | Add-Member -PassThru -NotePropertyMembers @{
        out = $process.StandardOutput.ReadToEndAsync()
        err = $process.StandardError.ReadToEndAsync()
    }
}

function Wait-Orrery($process) {
    Confirm-That ($process.WaitForExit(30000)) "an orrery command didn't end"
    $ran = [pscustomobject]@{ code = $process.ExitCode; out = $process.out.Result; err = $process.err.Result }
    # Nothing it prints has 32 hex digits in a row but a hub's token.
    Confirm-That ("$($ran.out)$($ran.err)" -cnotmatch '[0-9a-f]{32}') "orrery printed what looks like a token"
    $ran
}

function Invoke-Orrery($folder, [string[]]$arguments, $maker) {
    Wait-Orrery (Start-Orrery $folder $arguments $maker)
}

# The result of a command that has to succeed.
function Confirm-Ran($ran) {
    Confirm-That ($ran.code -eq 0) "orrery ended with code $($ran.code): $($ran.err)$($ran.out)"
    $ran.out | ConvertFrom-Json
}

# The error of a command that has to fail, which goes to stderr alone.
function Confirm-Error($ran, $code, $path) {
    Confirm-That ($ran.code -eq 1) "orrery ended with code $($ran.code) and not 1: $($ran.err)$($ran.out)"
    Confirm-That ($ran.out -eq '') "an error came with output: $($ran.out)"
    $failure = $ran.err | ConvertFrom-Json
    Confirm-That ($failure.code -ceq $code -and $failure.path -ceq $path) "it wasn't $code at '$path' but: $($ran.err)"
    $failure
}

function Read-Object($workspace, $object) {
    Get-Content -LiteralPath "$workspace\scenes\s_8xshnvnfwaxp\objects\$object.json" -Raw -Encoding UTF8
}

# Sets eight different values on the lamp, each from its own process.
function Start-Batch($workspace, $from, $to) {
    $values = @(
        @('name', 'Bright'), @('parent', $door), @('light.colour', '[0.5, 0.25, 0.125]'), @('light.kind', 'spot'),
        @('light.lumens', '1234'), @('transform.position', '[1, 2, 3]'), @('transform.rotation', '[0, 1, 0, 0]'),
        @('transform.scale', '[2, 2, 2]'))
    foreach ($each in $values[$from..$to]) {
        Start-Orrery $workspace @('object.set', "id=$lamp", "path=$($each[0])", "value=$($each[1])", '--maker', $each[0])
    }
}

# The eight values as object.get gives them.
function Confirm-Written($held, $where) {
    # Windows PowerShell 5.1 reads 1.0 as a decimal and prints it that way, so every number is made a double first.
    $numbers = { param($list) @($list | ForEach-Object { [double]$_ }) -join ' ' }
    $got = "$($held.name)|$($held.parent)|$(& $numbers $held.light.colour)|$($held.light.kind)|$(& $numbers $held.light.lumens)|" +
        "$(& $numbers $held.transform.position)|$(& $numbers $held.transform.rotation)|$(& $numbers $held.transform.scale)"
    $want = "Bright|$door|0.5 0.25 0.125|spot|1234|1 2 3|0 1 0 0|2 2 2"
    Confirm-That ($got -ceq $want) "$where holds $got and not $want"
}

# A port with nothing on it.
function Find-Port {
    $listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
    $listener.Start()
    $listener.LocalEndpoint.Port
    $listener.Stop()
}

# A hub.json that names this script, which is running and is no hub.
function Set-Address($workspace, $port) {
    $null = New-Item -ItemType Directory -Force -Path "$workspace\.orrery"
    [IO.File]::WriteAllText("$workspace\.orrery\hub.json", "{`"pid`": $PID, `"port`": $port, `"token`": `"$('0' * 32)`"}")
}

# Every file and folder under one, with sizes, times and contents.
function Read-Tree($folder) {
    @(Get-ChildItem -LiteralPath $folder -Recurse -Force | Sort-Object FullName | ForEach-Object {
            $holds = if (-not $_.PSIsContainer) { "$([IO.File]::ReadAllText($_.FullName)) $($_.LastWriteTimeUtc.Ticks)" }
            "$($_.FullName) $holds"
        }) -join "`n"
}

try {
    $null = New-Item -ItemType Directory -Path $scratch

    $check = '1, a hub starts and says where it is'
    $workspace = New-Workspace 'one'
    $first = Start-Hub $workspace
    $address = Wait-Address $first $workspace
    Confirm-That ($address.port -gt 0 -and $address.port -le 65535) "hub.json's port is $($address.port)"
    Confirm-That ($address.token -cmatch '^[0-9a-f]{32}$') "hub.json's token isn't 32 characters of hex"
    Confirm-Answer $address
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
    Confirm-Answer $address

    $check = '2, a hub waits for whatever else has the project'
    $workspace = New-Workspace 'held'
    $lock = Lock-Workspace $workspace
    # Names a process that has ended, so it's no hub.
    Set-Content -LiteralPath "$workspace\.orrery\hub.json" "{`"pid`": $($started[1].Id), `"port`": 1, `"token`": `"$('0' * 32)`"}"
    try {
        $refused = Start-Hub $workspace
        Confirm-Refused $refused 'Something else has the project'
        # From when the hub's process was made, so that a slow Start-Process can't pass for waiting.
        $waited = ($refused.ExitTime - $refused.StartTime).TotalSeconds
        Confirm-That ($waited -gt 9) "it gave up after $waited s"
        $patient = Start-Hub $workspace
        Start-Sleep -Milliseconds 500
        Confirm-That (-not $patient.HasExited) "it didn't wait: $(Read-Said $patient)"
    } finally {
        $lock.Close()
    }
    Confirm-Answer (Wait-Address $patient $workspace)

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
        Confirm-Answer (Wait-Address $winner $workspace)
    }

    $check = '4, a hub starts over what a killed one left'
    $old = Read-Address $workspace
    Stop-Outright $winner
    Confirm-That (Test-Path -LiteralPath "$workspace\.orrery\hub.json") "the killed hub left no hub.json to start over"
    $temporary = "$workspace\project.json.tmp"
    Set-Content -LiteralPath $temporary 'half'
    $next = Start-Hub $workspace
    $address = Wait-Address $next $workspace
    Confirm-Answer $address
    Confirm-That ($address.token -cne $old.token) "the new hub has the old token"
    Confirm-That (-not (Test-Path -LiteralPath $temporary)) "the temporary file a killed write left is still there"

    $check = '4, the left hub.json names another live process'
    Stop-Outright $next
    $address.pid = $PID
    [IO.File]::WriteAllText("$workspace\.orrery\hub.json", ($address | ConvertTo-Json))
    $next = Start-Hub $workspace
    Confirm-Answer (Wait-Address $next $workspace)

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

    $check = '5, a key stops the hub'
    $keys = Build-Sender
    foreach ($kind in 0, 1) {
        $check = "5, $(('Ctrl+C', 'Ctrl+Break')[$kind]) stops the hub"
        $workspace = New-Workspace "key $kind"
        $hub = Start-Hub $workspace
        $null = Wait-Address $hub $workspace
        Send-Key $keys $hub $kind
        Confirm-That ($hub.WaitForExit(20000)) "the hub went on running"
        Confirm-That ($hub.ExitCode -eq 0) "it ended with code $($hub.ExitCode) and not 0: $(Read-Said $hub)"
        Confirm-That (-not (Test-Path -LiteralPath "$workspace\.orrery\hub.json")) "hub.json is still there"
    }

    $check = '5, a file edited by hand reaches a running hub'
    $workspace = New-Workspace 'edited'
    $hub = Start-Hub $workspace
    $null = Wait-Address $hub $workspace
    $changed = (Read-Object $workspace $lamp).Replace('"name": "Lamp"', '"name": "Torch"')
    [IO.File]::WriteAllText("$workspace\scenes\s_8xshnvnfwaxp\objects\$lamp.json", $changed)
    $deadline = (Get-Date).AddSeconds(10)
    do {
        $held = Confirm-Ran (Invoke-Orrery $workspace @('object.get', "id=$lamp") 'kit')
    } while ($held.name -cne 'Torch' -and (Get-Date) -lt $deadline)
    Confirm-That ($held.name -ceq 'Torch') "10 s after the edit the hub still calls the lamp $($held.name)"
    Send-Key $keys $hub 0
    Confirm-That ($hub.WaitForExit(20000)) "the watching hub went on running after Ctrl+C"
    Confirm-That ($hub.ExitCode -eq 0) "it ended with code $($hub.ExitCode) and not 0: $(Read-Said $hub)"

    $check = '6, a write with no hub goes into the file'
    $workspace = New-Workspace 'alone'
    $set = @('object.set', "id=$lamp", 'path=light.lumens', 'value=450')
    $result = Confirm-Ran (Invoke-Orrery $workspace ($set + '--maker', 'remy'))
    Confirm-That ($result.was -eq 800) "it said the value was $($result.was)"
    Confirm-That ((Read-Object $workspace $lamp).Contains('"lumens": 450.0')) "the lamp's file doesn't have 450.0"
    # From a folder inside the project.
    $null = Confirm-Ran (Invoke-Orrery "$workspace\scenes" @('object.set', "id=$lamp", 'path=light.lumens', 'value=460') 'kit')
    Confirm-That ((Read-Object $workspace $lamp).Contains('"lumens": 460.0')) "a write from a folder inside didn't reach the file"
    $null = Confirm-Error (Invoke-Orrery $scratch @('status', '--maker', 'remy')) 'notFound' 'project.json'

    $check = '6, what needs a running hub says so'
    foreach ($each in @('undo'), @('redo'), @('history'), @('notices'), @('changes', 'since=0'), @('presence.join'), @('presence.tell'),
        @('presence.say', 'text=hello'), @('presence.list')) {
        $failure = Confirm-Error (Invoke-Orrery $workspace $each 'remy') 'busy' 'hub'
        Confirm-That ($failure.detail -ceq 'needs a running hub') "$($each[0]) said: $($failure.detail)"
    }

    $check = '7, a command says who sent it'
    foreach ($each in $set, @('status')) {
        $failure = Confirm-Error (Invoke-Orrery $workspace $each) 'invalid' 'maker'
        Confirm-That ($failure.detail.Contains('--maker') -and $failure.detail.Contains('ORRERY_MAKER')) "it said: $($failure.detail)"
    }
    $status = Confirm-Ran (Invoke-Orrery $workspace @('status') $foreign)
    Confirm-That ("$($status.makers)" -ceq $foreign) "the maker from ORRERY_MAKER came out as $($status.makers)"
    $status = Confirm-Ran (Invoke-Orrery $workspace @('status', '--maker', 'flag') 'variable')
    Confirm-That ("$($status.makers)" -ceq 'flag') "--maker didn't win: $($status.makers)"

    $check = '8, a typo is refused'
    $before = Read-Object $workspace $lamp
    $typos = @(
        @(($set + 'now'), 'invalid', 'now'),
        @(($set + 'value=1'), 'invalid', 'value'),
        @(($set + '=1'), 'invalid', '=1'),
        @(($set + '--force'), 'unknown', '--force'),
        @(($set + '--maker=remy'), 'unknown', '--maker=remy'),
        @(($set + 'maker=remy'), 'invalid', 'maker'),
        @(($set + '--maker'), 'invalid', '--maker'),
        @(($set + '--maker', 'kit', '--maker', 'kit'), 'invalid', '--maker'),
        @(@('validate', 'now'), 'invalid', 'now'),
        @(@('validate', 'deep=true'), 'unknown', 'deep'),
        @(@('migrate', 'deep=true'), 'unknown', 'deep'))
    foreach ($each in $typos) {
        $failure = Confirm-Error (Invoke-Orrery $workspace $each[0] 'remy') $each[1] $each[2]
        if ($each[2] -ceq 'maker') { Confirm-That ($failure.detail.Contains('--maker')) "maker=remy got: $($failure.detail)" }
    }
    Confirm-That ((Read-Object $workspace $lamp) -ceq $before) "a refused command changed the file"

    $check = '9, a value is read as JSON where it can be'
    $name = @('object.set', "id=$lamp", 'path=name', '--maker', 'remy')
    $null = Confirm-Error (Invoke-Orrery $workspace ($name + 'value=123')) 'mismatch' 'name'
    foreach ($each in @('"123"', '123'), @('a=b', 'a=b'), @("Lampe $foreign", "Lampe $foreign")) {
        $null = Confirm-Ran (Invoke-Orrery $workspace ($name + "value=$($each[0])"))
        $held = Confirm-Ran (Invoke-Orrery $workspace @('object.get', "id=$lamp") 'remy')
        Confirm-That ($held.name -ceq $each[1]) "value=$($each[0]) came out as $($held.name)"
    }
    Confirm-That ((Read-Object $workspace $lamp).Contains("`"name`": `"Lampe $foreign`"")) "the name isn't in the file"

    $check = '10, describe needs no project and no maker'
    $all = Confirm-Ran (Invoke-Orrery $scratch @('describe'))
    Confirm-That ($all.methods.'scene.create' -and $all.methods.'object.set') "describe doesn't list both kinds of method"
    $create = Confirm-Ran (Invoke-Orrery $scratch @('describe', 'method=object.create'))
    Confirm-That ($create.scene) "describe doesn't say object.create takes a scene"
    $light = Confirm-Ran (Invoke-Orrery $scratch @('describe', 'component=light'))
    Confirm-That ($light.fields.lumens) "describe doesn't give light's fields"
    $null = Confirm-Error (Invoke-Orrery $scratch @('describe', 'method=object.fly')) 'unknown' 'method'
    $null = Confirm-Error (Invoke-Orrery $scratch @('describe', 'component=wings')) 'unknown' 'component'

    $check = '10, help prints the usage'
    foreach ($each in 'help', '--help') {
        $ran = Invoke-Orrery $scratch @($each)
        Confirm-That ($ran.code -eq 0 -and $ran.err -eq '') "orrery $each ended with $($ran.code): $($ran.err)"
        Confirm-That ($ran.out.StartsWith('orrery <method>')) "orrery $each printed: $($ran.out)"
    }
    $ran = Invoke-Orrery $scratch @()
    Confirm-That ($ran.code -eq 1 -and $ran.out -eq '') "bare orrery ended with $($ran.code): $($ran.out)"

    $check = '11, a new project can be filled'
    $null = Confirm-Ran (Invoke-Orrery $scratch @('new', "made $foreign", "name=Game $foreign"))
    $made = Join-Path $scratch "made $foreign"
    $file = Get-Content -LiteralPath "$made\project.json" -Raw -Encoding UTF8 | ConvertFrom-Json
    Confirm-That ($file.name -ceq "Game $foreign") "project.json is named $($file.name)"
    $null = Confirm-Error (Invoke-Orrery $scratch @('new', "made $foreign", 'name=Again')) 'taken' '.gitattributes'
    $null = Confirm-Error (Invoke-Orrery $scratch @('new', 'unnamed')) 'invalid' 'name'
    $null = Confirm-Error (Invoke-Orrery $scratch @('new', 'numbered', 'name=1')) 'mismatch' 'name'
    $null = Confirm-Error (Invoke-Orrery $scratch @('new', 'name=Lost')) 'invalid' 'folder'
    Confirm-That (-not (Test-Path -LiteralPath "$scratch\unnamed")) "a refused new left a folder"
    $scene = Confirm-Ran (Invoke-Orrery $made @('scene.create', 'name=Hall') 'remy')
    $null = Confirm-Ran (Invoke-Orrery $made @('object.create', 'name=Chair', 'scene=Hall') 'remy')
    $listed = Confirm-Ran (Invoke-Orrery $made @('object.list', "scene=$($scene.id)") 'remy')
    Confirm-That ($listed.objects.name -ceq 'Chair') "the new object isn't listed"

    $check = '12, validate and migrate with no hub'
    $ran = Invoke-Orrery $made @('validate')
    Confirm-That ($ran.code -eq 0 -and $ran.out.Trim() -ceq 'no problems') "validate said $($ran.code): $($ran.out)$($ran.err)"
    Confirm-That ((Confirm-Ran (Invoke-Orrery $made @('migrate'))).rewritten -eq 0) "migrate rewrote a new project"
    [IO.File]::WriteAllText("$made\settings\simulation.json", '{')
    $ran = Invoke-Orrery $made @('validate')
    Confirm-That ($ran.code -eq 1) "validate ended with $($ran.code) over a broken file"
    Confirm-That (($ran.out | ConvertFrom-Json).problems[0].file -ceq 'settings/simulation.json') "validate said: $($ran.out)"

    $check = '13, a read with no hub leaves the folder as it was'
    $workspace = New-Workspace 'read'
    Set-Content -LiteralPath "$workspace\scenes\s_8xshnvnfwaxp\objects\$lamp.json.tmp" 'half'
    $tree = Read-Tree $workspace
    $reads = @(@('status'), @('scene.list'), @('object.list'), @('object.get', "id=$lamp"), @('validate'), @('describe'))
    foreach ($each in $reads) {
        $ran = Invoke-Orrery $workspace $each 'remy'
        Confirm-That ($ran.code -eq 0) "$($each[0]) ended with $($ran.code): $($ran.err)"
    }
    Confirm-That ((Read-Tree $workspace) -ceq $tree) "a read changed the project folder"

    $check = '14, a read never waits and a write waits its turn'
    $lock = Lock-Workspace $workspace
    try {
        $since = Get-Date
        $null = Confirm-Ran (Invoke-Orrery $workspace @('object.get', "id=$lamp") 'remy')
        Confirm-That (((Get-Date) - $since).TotalSeconds -lt 5) "a read waited for the claim"
        $writes = @(
            (Start-Orrery $workspace ($set + '--maker', 'remy')),
            (Start-Orrery $workspace @('scene.create', 'name=Attic', '--maker', 'remy')))
        Start-Sleep -Milliseconds 700
        foreach ($each in $writes) { Confirm-That (-not $each.HasExited) "a write didn't wait for the claim" }
    } finally {
        $lock.Close()
    }
    foreach ($each in $writes) { $null = Confirm-Ran (Wait-Orrery $each) }

    $check = '14, a write gives up on a claim that stays held'
    $before = Read-Object $workspace $lamp
    $lock = Lock-Workspace $workspace
    try {
        $since = Get-Date
        $failure = Confirm-Error (Invoke-Orrery $workspace @('object.set', "id=$lamp", 'path=name', 'value=Late') 'remy') 'busy' '.orrery/lock'
        $waited = ((Get-Date) - $since).TotalSeconds
        Confirm-That ($waited -gt 9 -and $waited -lt 20) "it gave up after $waited s"
        Confirm-That ($failure.detail.Contains('again')) "it doesn't say what to do: $($failure.detail)"
    } finally {
        $lock.Close()
    }
    Confirm-That ((Read-Object $workspace $lamp) -ceq $before) "a write that gave up changed the file"

    $check = '15, eight writes at once with no hub all land'
    foreach ($round in 1..3) {
        $workspace = New-Workspace "eight $round"
        foreach ($each in @(Start-Batch $workspace 0 7)) { $null = Confirm-Ran (Wait-Orrery $each) }
        Confirm-Written (Confirm-Ran (Invoke-Orrery $workspace @('object.get', "id=$lamp") 'remy')) 'the file'
    }

    $check = '16, writes and a hub that start together lose nothing'
    foreach ($round in 1..3) {
        $workspace = New-Workspace "together $round"
        $writes = @(Start-Batch $workspace 0 2)
        $hub = Start-Hub $workspace
        $writes += @(Start-Batch $workspace 3 7)
        foreach ($each in $writes) { $null = Confirm-Ran (Wait-Orrery $each) }
        $address = Wait-Address $hub $workspace
        # A file leaves defaults out, and none of the eight values is one.
        Confirm-Written (Read-Object $workspace $lamp | ConvertFrom-Json) 'the file'
        Confirm-Written (Get-Held $address $lamp) 'the hub'
        Stop-Outright $hub
    }

    $check = '17, a command goes to the hub that is running'
    $workspace = New-Workspace 'served'
    $hub = Start-Hub $workspace
    $address = Wait-Address $hub $workspace
    $null = Confirm-Ran (Invoke-Orrery $workspace @('object.set', "id=$lamp", 'path=light.lumens', 'value=300', '--maker', 'remy'))
    Confirm-That ((Read-Object $workspace $lamp).Contains('"lumens": 300.0')) "the lamp's file doesn't have 300.0"
    $null = Confirm-Ran (Invoke-Orrery $workspace @('object.set', "id=$lamp", 'path=name', "value=$foreign") $foreign)
    $status = Confirm-Ran (Invoke-Orrery $workspace @('status') 'remy')
    Confirm-That ($status.seq -eq 2) "the hub counts $($status.seq) changes, so a write went round it"
    Confirm-That ($status.makers -ccontains $foreign) "the hub has no maker $foreign but $($status.makers)"
    $failure = Confirm-Error (Invoke-Orrery $workspace ($set[0..2] + 'value=-1') 'remy') 'range' 'light.lumens'
    Confirm-That ($failure.want -and $failure.got) "the hub's error lost its want or got"
    $null = Confirm-Ran (Invoke-Orrery $workspace @('undo') $foreign)
    Confirm-That (-not (Read-Object $workspace $lamp).Contains($foreign)) "undo didn't go to the hub"

    $check = '18, validate runs beside a hub and migrate does not'
    $ran = Invoke-Orrery $workspace @('validate')
    Confirm-That ($ran.code -eq 0) "validate ended with $($ran.code): $($ran.out)$($ran.err)"
    $since = Get-Date
    $failure = Confirm-Error (Invoke-Orrery $workspace @('migrate')) 'busy' 'hub'
    Confirm-That (((Get-Date) - $since).TotalSeconds -lt 5) "migrate waited on a hub that is running"
    Confirm-That ($failure.detail.Contains('Stop')) "it doesn't say what to do: $($failure.detail)"

    $check = '19, a hub.json that names a live process and no hub locks nobody out'
    $other = New-Workspace 'stale'
    Set-Address $other (Find-Port)
    $null = Confirm-Ran (Invoke-Orrery $other @('object.get', "id=$lamp") 'remy')
    $null = Confirm-Ran (Invoke-Orrery $other ($set + '--maker', 'remy'))
    Confirm-That ((Read-Object $other $lamp).Contains('"lumens": 450.0')) "the write didn't reach the file"
    Confirm-That (-not (Test-Path -LiteralPath "$other\.orrery\hub.json")) "the dead hub.json is still there"
    [IO.File]::WriteAllText("$other\.orrery\hub.json", 'junk')
    $null = Confirm-Ran (Invoke-Orrery $other @('object.set', "id=$lamp", 'path=name', 'value=Junked') 'remy')
    # Another project's hub on the port, which turns the token away.
    Set-Address $other $address.port
    $null = Confirm-Ran (Invoke-Orrery $other @('object.set', "id=$lamp", 'path=name', 'value=Turned') 'remy')
    Confirm-That ((Read-Object $other $lamp).Contains('"name": "Turned"')) "the write didn't reach its own file"
    Confirm-That (-not (Read-Object $workspace $lamp).Contains('Turned')) "the write reached another project"

    $check = '20, a command that may have gone in is not sent or made again'
    $listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
    $listener.Start()
    try {
        Set-Address $other $listener.LocalEndpoint.Port
        $before = Read-Object $other $lamp
        $accepted = $listener.AcceptTcpClientAsync()
        $write = Start-Orrery $other @('object.set', "id=$lamp", 'path=name', 'value=Twice') 'remy'
        Confirm-That ($accepted.Wait(20000)) "orrery never connected"
        # Takes the whole request, then hangs up without an answer.
        Start-Sleep -Milliseconds 500
        $stream = $accepted.Result.GetStream()
        $buffer = [byte[]]::new(65536)
        while ($stream.DataAvailable) { $null = $stream.Read($buffer, 0, $buffer.Length) }
        $accepted.Result.Close()
        $null = Confirm-Error (Wait-Orrery $write) 'busy' 'hub'
        Confirm-That (-not $listener.Pending()) "it connected again"
        Confirm-That ((Read-Object $other $lamp) -ceq $before) "it wrote the file itself"
    } finally {
        $listener.Stop()
    }

    # No benchmark runs here, so nothing hangs on a clock.
    $check = '21, bench names what it has and needs the repository'
    $failure = Confirm-Error (Invoke-Orrery $scratch @('bench', 'fly')) 'unknown' 'name'
    Confirm-That ($failure.detail.Contains('roundTrip')) "it doesn't list the names: $($failure.detail)"
    $null = Confirm-Error (Invoke-Orrery $scratch @('bench', 'hubMemory')) 'notFound' 'build/dev'

    $check = '22, a seq from a hub that has since stopped is refused'
    $workspace = New-Workspace 'restarted'
    $lumens = { param($value) @('object.set', "id=$lamp", 'path=light.lumens', "value=$value", '--maker', 'remy') }
    $hub = Start-Hub $workspace
    $null = Wait-Address $hub $workspace
    foreach ($each in 101..105) { $null = Confirm-Ran (Invoke-Orrery $workspace (& $lumens $each)) }
    $read = Confirm-Ran (Invoke-Orrery $workspace @('changes', 'since=0') 'kit')
    Confirm-That ($read.seq -eq 5) "kit read up to $($read.seq) and not 5"
    Stop-Outright $hub
    $hub = Start-Hub $workspace
    $null = Wait-Address $hub $workspace
    foreach ($each in 201..208) { $null = Confirm-Ran (Invoke-Orrery $workspace (& $lumens $each)) }
    $running = (Confirm-Ran (Invoke-Orrery $workspace @('status') 'remy')).hub
    $ran = Invoke-Orrery $workspace @('changes', 'since=5', "hub=$($read.hub)") 'kit'
    $null = Confirm-Error $ran 'stale' 'hub'
    Confirm-That (-not $ran.err.Contains($running)) "the refusal gives the running hub's name: $($ran.err)"
    $ran = Invoke-Orrery $workspace @('changes', 'since=5') 'kit'
    $null = Confirm-Error $ran 'invalid' 'hub'
    Confirm-That (-not $ran.err.Contains($running)) "the refusal gives the running hub's name: $($ran.err)"
    $null = Confirm-Ran (Invoke-Orrery $workspace @('changes', 'since=0') 'kit')
    # With no hub to ask it's still the missing name that's refused, so nothing was sent.
    Stop-Outright $hub
    $null = Confirm-Error (Invoke-Orrery $workspace @('changes', 'since=5') 'kit') 'invalid' 'hub'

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
