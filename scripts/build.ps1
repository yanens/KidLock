param([ValidateSet('Debug','Release')][string]$Configuration = 'Release')
. "$PSScriptRoot/toolchain.ps1"
$repo = Split-Path $PSScriptRoot -Parent
$cmake = Find-CMake
$preset = 'windows-x64-' + $Configuration.ToLowerInvariant()
Push-Location $repo
try {
    Invoke-Checked $cmake @('--preset', $preset)
    Invoke-Checked $cmake @('--build', '--preset', $preset)
} finally { Pop-Location }