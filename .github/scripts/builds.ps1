# Says whether a pull request has to be built, from the paths it changes: true or false.
param([string[]]$paths)

# What can't change the build. Everything else builds, so that a folder nobody thought of is built and not skipped.
# Of .github, only the workflow and what the build job runs can change it.
$never = '\.md$|^(docs|reports|\.claude|prototypes|\.githooks)/|^\.github/(?!workflows/ci\.yml$|scripts/summary\.ps1$)'
if ($paths | Where-Object { $_ -and $_ -notmatch $never }) { 'true' } else { 'false' }
