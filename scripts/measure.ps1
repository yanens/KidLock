param(
    [ValidateSet('Idle','IdleHost','Tray','Observe')][string]$Mode = 'Observe',
    [ValidateRange(1,60)][int]$Seconds = 16
)
. "$PSScriptRoot/toolchain.ps1"
$repo = Split-Path $PSScriptRoot -Parent
$bin = Join-Path $repo 'out/build/windows-x64-release/bin/Release'
$destination = Join-Path $repo ('out/measurements/' + $Mode.ToLowerInvariant() + '-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $destination | Out-Null
$app = $null
if ($Mode -ne 'Observe' -and $Seconds -lt 16) { throw 'Idle baselines require at least 16 seconds.' }
if ($Mode -ne 'Observe') {
    if (Get-Process KidLock -ErrorAction SilentlyContinue) {
        throw 'Close existing KidLock windows before an isolated idle baseline.'
    }
    $argument = switch ($Mode) { 'Idle' { '--measure-idle' } 'Tray' { '--measure-tray' } default { '--measure-idle-host' } }
    $watch = [Diagnostics.Stopwatch]::StartNew()
    # Measured runs write diagnostics beside the measurement, never into user data.
    $env:KIDLOCK_DATA_DIRECTORY = Join-Path $destination 'data'
    $app = Start-Process -FilePath "$bin/KidLock.exe" -ArgumentList $argument -WindowStyle Hidden -PassThru
    $ready = $app.WaitForInputIdle(3000)
    $watch.Stop()
    if ($app.HasExited) { throw "Baseline exited before sampling; exit code $($app.ExitCode)." }
    @"
Mode: $Mode
App SHA256: $((Get-FileHash -LiteralPath "$bin/KidLock.exe" -Algorithm SHA256).Hash)
Host SHA256: $((Get-FileHash -LiteralPath "$bin/KidLock.InputHost.exe" -Algorithm SHA256).Hash)
Ready for input: $ready
Launch to WaitForInputIdle (ms): $($watch.Elapsed.TotalMilliseconds)
Visibility: $(if ($Mode -eq 'Tray') { 'main window shown without activation for 1.5 s (preview painted), then hidden to the tray with preview graphics released' } else { 'hidden native parent' }); no global hooks or raw registration
Automatic parent exit: 15 seconds
Active/fullscreen performance: not measured by this baseline
"@ | Set-Content -LiteralPath "$destination/METHOD.txt" -Encoding UTF8
}
Invoke-Checked "$bin/KidLock.Measure.exe" @('--seconds', "$Seconds", '--output', "$destination/metrics.csv")
if ($app -and -not $app.WaitForExit(5000)) {
    throw 'Idle baseline did not exit on its deadline. No process was forcibly terminated.'
}
if ($app -and $app.ExitCode -ne 0) { throw "Baseline exited with code $($app.ExitCode)." }
$rows = Import-Csv -LiteralPath "$destination/metrics.csv"
$summary = foreach ($group in ($rows | Group-Object role,pid)) {
    $first = $group.Group | Select-Object -First 1
    $last = $group.Group | Select-Object -Last 1
    $elapsed = [double]$last.elapsed_ms - [double]$first.elapsed_ms
    $logicalLine = Get-Content -LiteralPath "$destination/HARDWARE.txt" | Where-Object { $_ -like 'logical_processors=*' }
    $logical = [double]($logicalLine -split '=')[1]
    $cpu = if ($elapsed -gt 0) { ([double]$last.cpu_100ns - [double]$first.cpu_100ns) / $elapsed / 10000 / $logical * 100 } else { 0 }
    [pscustomobject]@{
        Role = $first.role
        Samples = $group.Count
        PeakWorkingSetMiB = [math]::Round(($group.Group | Measure-Object working_set_bytes -Maximum).Maximum / 1MB, 2)
        # Last sample: the settled state (for Tray, after the window went to the tray).
        LastWorkingSetMiB = [math]::Round([double]$last.working_set_bytes / 1MB, 2)
        PeakPrivateMiB = [math]::Round(($group.Group | Measure-Object private_bytes -Maximum).Maximum / 1MB, 2)
        CpuMachinePercent = [math]::Round($cpu, 3)
        PeakThreads = ($group.Group | Measure-Object threads -Maximum).Maximum
        PeakHandles = ($group.Group | Measure-Object handles -Maximum).Maximum
        PeakGdi = ($group.Group | Measure-Object gdi -Maximum).Maximum
        PeakUser = ($group.Group | Measure-Object user -Maximum).Maximum
    }
}
$summary | ConvertTo-Json | Set-Content -LiteralPath "$destination/SUMMARY.json" -Encoding UTF8
$summary | Format-Table -AutoSize
Write-Output "Measurement evidence: $destination"