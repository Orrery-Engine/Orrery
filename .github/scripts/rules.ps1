# The engine's rules that can be broken without a test failing, read from the files. CI's rules job runs it, and so can
# you, from the repository root: .github/scripts/rules.ps1 .
# Every fault is printed in one run, and on GitHub each one shows beside its line in the pull request.
param([Parameter(Mandatory)][string]$folder)

$ErrorActionPreference = 'Stop'

# The order includes point in. A folder may include itself and the ones before it, except that sim stops at command:
# it doesn't use hub, and nothing uses sim. A new engine folder needs a place here.
$order = 'core', 'describe', 'world', 'project', 'command', 'hub', 'sim'
$allowed = @{}
foreach ($layer in $order) { $allowed[$layer] = $order[0..$order.IndexOf($layer)] }
$allowed.sim = 'core', 'describe', 'world', 'project', 'command', 'sim'

$root = (Resolve-Path -LiteralPath $folder).ProviderPath
$faults = [Collections.Generic.List[string]]::new()

function Add-Fault($file, $line, $message) {
    if ($env:GITHUB_ACTIONS -eq 'true') { $faults.Add("::error file=$file,line=$line::$($message.Replace('%', '%25'))") }
    else { $faults.Add("${file}:${line}: $message") }
}

# A path with its . and .. worked out, the way the compiler reads it.
function Join-Parts($path) {
    $parts = [Collections.Generic.List[string]]::new()
    foreach ($part in $path.Split('/')) {
        if ($part -eq '..' -and $parts.Count) { $parts.RemoveAt($parts.Count - 1) }
        elseif ($part -ne '.' -and $part -ne '') { $parts.Add($part) }
    }
    $parts -join '/'
}

# C++ with its comments and raw strings emptied, so that an include written inside one isn't read as an include. Other
# strings stay, as an include's path is one. A quote after a number's digit separates digits and opens nothing.
$literals = [regex]('(?<empty>//(?:\\\r?\n|[^\n])*|/\*[\s\S]*?\*/|(?:u8|[uUL])?R"(?<end>[^ ()\\\t\r\n]{0,16})\([\s\S]*?\)\k<end>")' +
    '|"(?:\\.|[^"\\\n])*"|(?<!\b[0-9][0-9A-Za-z'']*)''(?:\\.|[^''\\\n])*''')
$blank = [Text.RegularExpressions.MatchEvaluator] {
    param($match)
    if ($match.Groups['empty'].Success) { ' ' + ($match.Value -replace '[^\n]') } else { $match.Value }
}

$code = foreach ($top in 'engine', 'apps', 'tests') {
    if (Test-Path -LiteralPath "$root/$top") {
        Get-ChildItem -LiteralPath "$root/$top" -Recurse -File |
            Where-Object Extension -In '.h', '.hpp', '.inl', '.c', '.cc', '.cpp' |
            ForEach-Object { [pscustomobject]@{ path = $_.FullName.Substring($root.Length + 1).Replace('\', '/'); full = $_.FullName } }
    }
}

# Looked up without regard to capitals, because Windows compiles "Hub/hub.h" and Linux wouldn't find it.
$known = @{}
foreach ($file in $code) { $known[$file.path] = $true }

$strangers = @{}
foreach ($file in $code | Sort-Object path) {
    $parts = $file.path.Split('/')
    # Empty for a file outside the engine and for one straight in it, like pch.h.
    $layer = if ($parts[0] -eq 'engine' -and $parts.Count -gt 2) { $parts[1] } else { '' }
    if ($layer -and $layer -notin $order -and -not $strangers[$layer]) {
        $strangers[$layer] = $true
        Add-Fault $file.path 1 "engine/$layer has no place in the include order. Give it one in .github/scripts/rules.ps1."
    }

    $number = 0
    foreach ($line in $literals.Replace([IO.File]::ReadAllText($file.full), $blank).Split("`n")) {
        $number++
        if ($line -notmatch '^\s*#\s*include\s*(?:"(?<quoted>[^"]+)"|<(?<angled>[^>]+)>)') { continue }
        $quoted = $Matches.ContainsKey('quoted')
        $included = "$($Matches.quoted)$($Matches.angled)".Replace('\', '/')

        if ($included -eq 'windows.h' -and $file.path -ne 'engine/core/windows.cpp') {
            Add-Fault $file.path $number 'Only engine/core/windows.cpp includes <windows.h>. Put the call there, behind engine/core/platform.h.'
        }

        if ($parts[0] -ne 'engine' -or ($layer -and $layer -notin $order)) { continue }
        # A quoted include is looked for beside the file first, then from engine. One found in neither is a library's.
        $target = Join-Parts "engine/$included"
        if ($quoted) {
            $beside = Join-Parts "$($parts[0..($parts.Count - 2)] -join '/')/$included"
            if ($known[$beside]) { $target = $beside }
        }
        if (-not $known[$target]) { continue }
        $to = $target.Split('/')
        if ($to.Count -le 2 -or $to[0] -ne 'engine' -or $to[1] -notin $order) { continue }

        $used = $to[1].ToLower()
        if (-not $layer) {
            Add-Fault $file.path $number "$($file.path) belongs to no folder, so it includes none of them. Take $included out, or move this file into a folder."
        } elseif ($used -notin $allowed[$layer]) {
            Add-Fault $file.path $number "$layer can't include from $used. Includes point one way, $($order[0..5] -join ', '), and sim uses all of those but hub. Move the code, or what it needs, so the include isn't needed."
        }
    }
}

$pins = 'cmake/deps.cmake'
if (-not (Test-Path -LiteralPath "$root/$pins")) {
    Add-Fault $pins 1 'cmake/deps.cmake is missing. It is where every library is declared and pinned.'
} else {
    # The words of each FetchContent_Declare, each with its line and that line's comment.
    $words = $null
    $number = 0
    foreach ($line in [IO.File]::ReadAllLines("$root/$pins")) {
        $number++
        $text, $comment = $line.Split('#', 2)
        if ($null -eq $words) {
            if ($text -notmatch '^\s*FetchContent_Declare\s*\((?<rest>.*)$') { continue }
            $text = $Matches.rest
            $words = [Collections.Generic.List[object]]::new()
            $start = $number
        }
        foreach ($word in ($text.Split(')')[0] -split '\s+' -ne '')) {
            $words.Add([pscustomobject]@{ text = $word.Trim('"'); line = $number; comment = "$comment".Trim() })
        }
        if (-not $text.Contains(')')) { continue }

        $library = $words[0].text
        $tag = [array]::IndexOf([string[]]$words.text, 'GIT_TAG')
        if ($tag -lt 0 -or $tag + 1 -ge $words.Count) {
            Add-Fault $pins $start "$library has no GIT_TAG. Pin it to the full commit hash of a release, with the tag after it: GIT_TAG <40 characters> # <tag>"
        } else {
            $hash = $words[$tag + 1]
            if ($hash.text -notmatch '^[0-9a-f]{40}$') {
                Add-Fault $pins $hash.line "$library is pinned to '$($hash.text)', which can move. Use the release's full commit hash, 40 hex characters."
            } elseif (-not $hash.comment) {
                Add-Fault $pins $hash.line "$library's hash doesn't say which release it is. Write the tag after it on the same line: # <tag>"
            }
        }
        $words = $null
    }
}

$faults
if ($faults.Count) { exit 1 }
exit 0
