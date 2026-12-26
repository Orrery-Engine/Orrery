# Says whether a pull request has to be built, from the paths it changes: true or false.
param([string[]]$paths)

# What can't change the build. Everything else builds, so that a folder nobody thought of is built and not skipped.
# The linters' settings are among them. Of .github, only ci.yml, ci-build.yml and what the build job runs can change it.
$never = '\.md$|^(docs|reports|\.claude|prototypes|\.githooks)/|^\.(clang-format|codespellrc|editorconfig|markdown-lint\.yml|prettierrc|powershell-psscriptanalyzer\.psd1)$|^\.github/(?!workflows/ci(-build)?\.yml$|scripts/(summary|reach|run|builds|toolset)\.ps1$)'
if ($paths | Where-Object { $_ -and $_ -notmatch $never }) { 'true' } else { 'false' }
