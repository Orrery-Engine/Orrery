# Writes what the issue about a red main says: its title and one entry, which opens the issue or goes under it as a
# comment. It only writes the text, so it can be run by hand:
# .github/scripts/red.ps1 -subject 'Merge pull request #61 from x' -commit abc1234 -run https://example.com -ended failure
param([string]$subject, [string]$commit, [string]$run, [string]$ended)

# GitHub writes this subject for every merge of a pull request. Only the number is taken from it, as the rest is the
# name of a branch, which can be anything.
$merge = "Commit $commit"
if ($subject -cmatch '^Merge pull request #(\d+) from ') {
    $merge = "The merge of #$($Matches[1]) ($commit)"
}

$what = if ($ended -ceq 'cancelled') { 'was cancelled or ran out of time, so nobody knows yet whether main is sound' } else { 'failed' }

[pscustomobject]@{
    # main.yml finds the open issue by this title, so there's only ever one.
    title = 'main is red'
    body  = "$merge got a full run on ``main``, and it $what. [The run]($run) has the log and the summary.`n`n" +
        'It goes back to the job that made the change. Close this once a full run on `main` has passed.'
}
