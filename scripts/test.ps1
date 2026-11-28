param([ValidateSet('Debug','Release')][string]$Configuration = 'Release')
. "$PSScriptRoot/toolchain.ps1"
$repo = Split-Path $PSScriptRoot -Parent
$cmake = Find-CMake
$ctest = Join-Path (Split-Path $cmake -Parent) 'ctest.exe'
$preset = 'windows-x64-' + $Configuration.ToLowerInvariant()
Push-Location $repo
try { Invoke-Checked $ctest @('--preset', $preset) }
finally { Pop-Location }