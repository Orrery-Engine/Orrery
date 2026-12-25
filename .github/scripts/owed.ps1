# Says whether main owes a full run for what was just pushed to it, and why. It only reads what it's given, so
# tests/rules.ps1 can try it. Whatever it can't tell owes one.
# $same is whether the push is one pull request whose branch already held these same files. $paths is what it changed,
# and $titles what gate left on the branch's last commit.
param([bool]$same, [string[]]$paths, [string[]]$titles)

$ErrorActionPreference = 'Stop'

# This leans on main taking only a branch that's up to date, which is a setting of the rule on main. With that, what
# lands is file for file what the pull request's own run built, and a second full run would tell nobody anything. If
# the setting is ever turned off, a branch that was behind lands as files no run has seen, and each one owes a run.
if (-not $same) {
    return [pscustomobject]@{ run = $true; why = "what landed isn't one pull request that was up to date with main" }
}

if ((& "$PSScriptRoot/builds.ps1" $paths) -ceq 'false') {
    return [pscustomobject]@{ run = $false; why = 'nothing in it can change the build' }
}

# The two titles are the ones gate writes in ci.yml.
if ($titles -ccontains 'Ran every test') {
    return [pscustomobject]@{ run = $false; why = "the pull request's own run covered every test" }
}
if ($titles -ccontains 'Skipped some tests') {
    return [pscustomobject]@{ run = $true; why = "the pull request's own run skipped some tests" }
}

[pscustomobject]@{ run = $true; why = "gate doesn't say what the pull request's own run covered" }
