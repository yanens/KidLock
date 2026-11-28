# Offscreen visual QA. Renders the application's own hidden windows (WM_PRINT) and scene
# frames (software WIC target) for every language, theme and the listed DPIs. Never arms
# hooks, never registers Raw Input and never writes the user's real configuration.
param([ValidateSet('Debug','Release')][string]$Configuration = 'Release')
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
$bin = Join-Path $repo ("out/build/windows-x64-" + $Configuration.ToLowerInvariant() + "/bin/$Configuration")
$app = Join-Path $bin 'KidLock.exe'
if (-not (Test-Path -LiteralPath $app)) { throw "Build output missing: $app. Run scripts/build.ps1 first." }
$destination = Join-Path $repo ('out/qa/visual-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + [guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $destination | Out-Null
$previous = $env:KIDLOCK_DATA_DIRECTORY
try {
    $env:KIDLOCK_DATA_DIRECTORY = Join-Path $destination 'data'
    $process = Start-Process -FilePath $app -ArgumentList '--ui-gallery' -WindowStyle Hidden -PassThru -Wait
    if ($process.ExitCode -ne 0) { throw "Gallery exited with code $($process.ExitCode)." }
} finally { $env:KIDLOCK_DATA_DIRECTORY = $previous }
$gallery = Get-ChildItem -LiteralPath (Join-Path $destination 'data/diagnostics') -Directory -Filter 'ui-gallery-*' | Select-Object -First 1
if (-not $gallery) { throw 'Gallery output missing.' }
$images = Get-ChildItem -LiteralPath $gallery.FullName -Filter '*.png'
if ($images.Count -eq 0) { throw 'Gallery produced no images.' }
$empty = $images | Where-Object { $_.Length -lt 1024 }
if ($empty) { throw "Suspiciously small images: $($empty.Name -join ', ')" }
"images=$($images.Count)`nlocation=$($gallery.FullName)" | Set-Content -LiteralPath (Join-Path $destination 'SUMMARY.txt') -Encoding UTF8
Write-Output "Visual QA: $($images.Count) images in $($gallery.FullName)"
exit 0
