param(
    [ValidateSet('Production','Probe')][string]$Package = 'Production',
    # Probe packages are versioned independently of the product; the label is explicit.
    [string]$ProbeVersion = '',
    # A stable package (empty KIDLOCK_CANDIDATE) is only built after the parent completed the
    # supervised acceptance described in docs/ACCEPTANCE.md and says so explicitly.
    [switch]$ConfirmSupervisedAcceptance
)
# Builds, tests and packages a release candidate into artifacts/. The package name and
# version come from the CMake-generated BUILD_VERSION.txt (project() version plus the
# KIDLOCK_MILESTONE / KIDLOCK_CANDIDATE cache variables). Existing artifacts are never
# replaced: raise KIDLOCK_CANDIDATE (for example -DKIDLOCK_CANDIDATE=RC2) instead.
. "$PSScriptRoot/toolchain.ps1"
$repo = Split-Path $PSScriptRoot -Parent
$artifacts = Join-Path $repo 'artifacts'

function Read-BuildVersion([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { throw "Build version metadata missing: $Path" }
    $values = @{}
    foreach ($line in Get-Content -LiteralPath $Path) {
        if ($line -match '^([a-z]+)=(.*)$') { $values[$Matches[1]] = $Matches[2] }
    }
    foreach ($key in @('version','milestone','candidate','package')) {
        if (-not $values.ContainsKey($key)) { throw "Build version metadata lacks '$key'." }
    }
    return $values
}
function Invoke-Smoke([string]$Executable, [string]$Argument, [string]$DataDirectory) {
    # Smoke checks never touch the user's real data directory.
    $previous = $env:KIDLOCK_DATA_DIRECTORY
    $env:KIDLOCK_DATA_DIRECTORY = $DataDirectory
    try {
        $process = Start-Process -FilePath $Executable -ArgumentList $Argument -WindowStyle Hidden -PassThru
        if (-not $process.WaitForExit(20000)) { throw "Smoke check timed out: $Argument" }
        if ($process.ExitCode -ne 0) { throw "Smoke check failed ($($process.ExitCode)): $Argument" }
    } finally { $env:KIDLOCK_DATA_DIRECTORY = $previous }
}

if ($Package -eq 'Production') {
    & "$PSScriptRoot/build.ps1" -Configuration Release
    & "$PSScriptRoot/test.ps1" -Configuration Release
    $buildRoot = Join-Path $repo 'out/build/windows-x64-release'
    $metadata = Read-BuildVersion (Join-Path $buildRoot 'BUILD_VERSION.txt')
    $name = $metadata.package
    $stable = [string]::IsNullOrWhiteSpace($metadata.candidate)
    if ($stable -and -not $ConfirmSupervisedAcceptance) {
        throw 'Stable packages require -ConfirmSupervisedAcceptance after the supervised acceptance in docs/ACCEPTANCE.md.'
    }
    $versionText = if ($stable) { $metadata.version } else { "$($metadata.version) ($($metadata.milestone) $($metadata.candidate))" }
    $classification = if ($stable) { 'stable release for supervised use' } else { 'supervised acceptance release candidate' }
    # test.ps1 throws on any failure, so reaching this line means every listed test passed.
    $ctest = Join-Path (Split-Path (Find-CMake) -Parent) 'ctest.exe'
    $listed = & $ctest --preset windows-x64-release -N 2>$null | Select-String '^Total Tests:\s*(\d+)'
    $testCount = if ($listed) { $listed.Matches[0].Groups[1].Value } else { 'unknown' }
    $revisionLine = Select-String -LiteralPath "$repo/src/app/application/manual_results.h" -Pattern 'safetyRevision=(\d+)'
    $safetyRevision = if ($revisionLine) { $revisionLine.Matches[0].Groups[1].Value } else { 'unknown' }
} else {
    if ($ProbeVersion -notmatch '^P\d+(\.\d+)*$') { throw 'Probe packages need an explicit -ProbeVersion such as P0.1.' }
    & "$PSScriptRoot/build-probe.ps1" -Configuration Release
    $name = "KidLock-InputProbe-$ProbeVersion-win-x64.zip"
    $versionText = "$ProbeVersion diagnostic probe"
    $classification = 'diagnostic probe'
}
$target = Join-Path $artifacts $name
if (Test-Path -LiteralPath $target) {
    throw "Artifact exists; refusing to overwrite: $name. Raise the candidate label instead."
}
$buildId = [guid]::NewGuid().ToString('N')
$workspace = Join-Path $repo "out/package/$buildId"
$stage = Join-Path $workspace 'stage'
$verify = Join-Path $workspace 'extracted'
if (Test-Path -LiteralPath $workspace) { throw "Staging collision: $workspace" }
New-Item -ItemType Directory -Path $stage -Force | Out-Null
if ($Package -eq 'Production') {
    $bin = Join-Path $buildRoot 'bin/Release'
    $binaries = @('KidLock.exe','KidLock.InputHost.exe')
    foreach ($file in $binaries) { Copy-Item -LiteralPath (Join-Path $bin $file) -Destination $stage }
    Copy-Item -LiteralPath "$repo/docs/USER_GUIDE.md" -Destination "$stage/USER_GUIDE.md"
    Copy-Item -LiteralPath "$repo/docs/LICENSE_NOTICES.txt" -Destination "$stage/LICENSE_NOTICES.txt"
    $executable = Join-Path $stage 'KidLock.exe'
} else {
    $bin = Join-Path $repo 'out/build/probe-release/Release'
    $binaries = @('KidLock.InputProbe.exe')
    Copy-Item -LiteralPath (Join-Path $bin 'KidLock.InputProbe.exe') -Destination $stage
    Copy-Item -LiteralPath "$repo/tools/input-probe/README.md" -Destination "$stage/README.md"
    Copy-Item -LiteralPath "$repo/tools/input-probe/Start-Probe.cmd" -Destination $stage
    $executable = Join-Path $stage 'KidLock.InputProbe.exe'
}
$revision = & git -C $repo rev-parse --verify --quiet HEAD 2>$null
if ($LASTEXITCODE -ne 0 -or -not $revision) { $revision = 'no Git commit (uncommitted working tree)' }
$sourceFiles = @()
foreach ($folder in @('src','tools','tests','docs','scripts','assets')) {
    $sourceFiles += Get-ChildItem -LiteralPath "$repo/$folder" -Recurse -File
}
foreach ($file in @('CMakeLists.txt','CMakePresets.json','README.md','AGENTS.md','CHANGELOG.md','.gitignore')) {
    $sourceFiles += Get-Item -LiteralPath "$repo/$file"
}
$digestText = foreach ($file in ($sourceFiles | Sort-Object FullName)) {
    $relative = $file.FullName.Substring($repo.Length + 1).Replace('\','/')
    "$relative $((Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash)"
}
$sha = [Security.Cryptography.SHA256]::Create()
try {
    $treeHash = [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes(($digestText -join "`n")))).Replace('-','')
} finally { $sha.Dispose() }
@"
Product: KidLock
Version: $versionText
Milestone: $($metadata.milestone)
Release candidate: $(if ($stable) { "none (stable)" } else { $metadata.candidate })
Safety revision: $safetyRevision
Classification: $classification
Package: $name
Build identifier: $buildId
Build timestamp UTC: $((Get-Item -LiteralPath $executable).LastWriteTimeUtc.ToString('o'))
Package timestamp UTC: $([DateTime]::UtcNow.ToString('o'))
Source revision: $revision
Source tree SHA256: $treeHash
Target architecture: Windows x64
Build: MSVC C++20, CMake, Release, static CRT
Runtime requirements: Windows 11 interactive desktop and Windows system DLLs.
External assets/runtime packages bundled: none.
Safety status: supervised use only. Not certified for unattended or unsupervised use.
Verification: Release build; $testCount of $testCount automated tests passed (unarmed; no hooks armed,
  no protective windows shown, audio tested with a mock backend only); extracted files smoke-tested.
Physical acceptance: P1 reported complete by the user (overall confirmation). P2 and P3 supervised
  checklists (docs/ACCEPTANCE.md, final groups A-I) prepared; $(if ($stable) { 'recorded as accepted by the user before stable promotion' } else { 'NOT executed - pending physical verification' }).
  Automated checks do not prove physical interception.
Audio: optional, off by default, loaded on demand from Windows (XAudio2 2.9); never in InputHost.
Clean-machine portability: not yet tested on a separate pristine Windows installation.
Known limitations:
  - Supervised use only. Ctrl+Alt+Delete, the Windows secure desktop and power or session changes
    are never blocked; KidLock restores the desktop when they occur.
  - Unlimited sessions stay unavailable until the 10 critical recovery checks are recorded as passed
    by a parent for safety revision $safetyRevision on this computer.
  - Hardware-specific behaviour (special keyboard keys, touchpads, pens, game controllers, remote
    desktop, multiple GPUs) has not been verified on hardware.
  - Audible sound output, tearing-free presentation and the P3 input-delivery change (rapid typing,
    held keys, pointer smoothness) are pending physical verification.
  - Not code-signed; Windows SmartScreen may warn on first start.
"@ | Set-Content -LiteralPath "$stage/BUILD_INFO.txt" -Encoding UTF8
$candidate = Join-Path $workspace $name
Compress-Archive -Path "$stage/*" -DestinationPath $candidate
Expand-Archive -LiteralPath $candidate -DestinationPath $verify
$expected = @(Get-ChildItem -LiteralPath $stage -File | Select-Object -ExpandProperty Name | Sort-Object)
$actual = @(Get-ChildItem -LiteralPath $verify -File | Select-Object -ExpandProperty Name | Sort-Object)
if (Compare-Object $expected $actual) { throw 'Unexpected package contents after extraction.' }
foreach ($file in $binaries) {
    if ((Get-FileHash -LiteralPath (Join-Path $verify $file)).Hash -ne (Get-FileHash -LiteralPath (Join-Path $bin $file)).Hash) {
        throw "Extracted binary mismatch: $file"
    }
}
if ($Package -eq 'Production') {
    $product = (Get-Item -LiteralPath (Join-Path $verify 'KidLock.exe')).VersionInfo.ProductVersion
    if ($product -ne $versionText) { throw "Extracted version mismatch: '$product' vs '$versionText'" }
    $smokeData = Join-Path $workspace 'smoke-data'
    foreach ($argument in @('--smoke-test','--ipc-smoke-test','--scene-smoke-test','--acceptance-smoke-test',
            '--settings-smoke-test','--safety-check-smoke-test')) {
        Invoke-Smoke (Join-Path $verify 'KidLock.exe') $argument (Join-Path $smokeData $argument.TrimStart('-'))
    }
    $previous = $env:KIDLOCK_DATA_DIRECTORY
    $env:KIDLOCK_DATA_DIRECTORY = Join-Path $smokeData 'input-host'
    try { Invoke-Checked (Join-Path $verify 'KidLock.InputHost.exe') @('--smoke-test') }
    finally { $env:KIDLOCK_DATA_DIRECTORY = $previous }
} else {
    Invoke-Checked (Join-Path $verify 'KidLock.InputProbe.exe') @('--smoke-test')
}
New-Item -ItemType Directory -Path $artifacts -Force | Out-Null
# Fail rather than replace even if another process created the destination meanwhile.
[IO.File]::Copy($candidate, $target, $false)
Write-Output "Verified candidate artifact: $target"
Write-Output "Build identifier: $buildId"
Write-Output "SHA256: $((Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash)"
