# Reads a pull request's description for the rules job. A pull request names the issue it's for, or says why it has
# none, so whatever reaches main can be traced to where it was asked for. ci-rules.yml fetches the description and this
# only reads it, so tests/rules.ps1 can try descriptions on it.
param([string]$description)

# The template's own comments mention all three lines, so comments come out before anything is read.
$text = $description -replace '<!--[\s\S]*?-->'
if ($text -match '(?im)^[ \t]*([-*+][ \t]+)?((closes|fixes|part of) #\d+|no issue:[ \t]*\S)') { exit 0 }

$message = 'The pull request names no issue. Put Closes #12, Part of #12, or No issue: and the reason, at the start of a line in the description. Then re-run the failed jobs, which reads it again without a new push.'
if ($env:GITHUB_ACTIONS -eq 'true') { "::error::$message" } else { $message }
exit 1
