param([ValidateSet('Debug','Release')][string]$Configuration = 'Release')
. "$PSScriptRoot/toolchain.ps1"
$repo = Split-Path $PSScriptRoot -Parent
$cmake = Find-CMake
$build = Join-Path $repo ('out/build/probe-' + $Configuration.ToLowerInvariant())
Invoke-Checked $cmake @('-S', "$repo/tools/input-probe", '-B', $build,
    '-G', 'Visual Studio 17 2022', '-A', 'x64')
Invoke-Checked $cmake @('--build', $build, '--config', $Configuration)