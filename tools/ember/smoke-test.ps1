# SPDX-FileCopyrightText: Copyright 2026 Ember contributors
# SPDX-License-Identifier: GPL-3.0-or-later

# Unpacks a release zip into a new folder, starts the program with an empty portable `user` folder and
# checks that it stays up with a window, writes only to that folder, and closes when asked. Saves a
# screenshots: the first question, the home page and the settings. It cannot test games or the graphics driver: CI runners have no GPU.
param(
    [Parameter(Mandatory)] [string]$Zip,
    [Parameter(Mandatory)] [string]$Exe,
    [Parameter(Mandatory)] [string]$Out,
    [int]$Seconds = 25
)
$ErrorActionPreference = 'Stop'

New-Item -ItemType Directory -Force $Out | Out-Null
$app = Join-Path ([IO.Path]::GetTempPath()) ("ember-smoke-" + [guid]::NewGuid().ToString('N'))
Expand-Archive $Zip -DestinationPath $app
New-Item -ItemType Directory (Join-Path $app 'user') | Out-Null
$roaming = 'ember-emu', 'fritchii', 'lichii', 'eden' | ForEach-Object { Join-Path $env:APPDATA $_ }
$before = @($roaming | Where-Object { Test-Path $_ })

function Save-Screen([string]$Path) {
    try {
        Add-Type -AssemblyName System.Windows.Forms, System.Drawing
        $area = [System.Windows.Forms.SystemInformation]::VirtualScreen
        $bitmap = New-Object System.Drawing.Bitmap $area.Width, $area.Height
        $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
        $graphics.CopyFromScreen($area.Location, [System.Drawing.Point]::Empty, $area.Size)
        $bitmap.Save($Path)
        $graphics.Dispose(); $bitmap.Dispose()
    } catch { Write-Host "::warning::No screenshot: $_" }
}

# A key for the program's window in front. Only for an unattended runner.
function Send-Key([string]$Keys) {
    $shell = New-Object -ComObject WScript.Shell
    $null = $shell.AppActivate($process.Id)
    Start-Sleep -Milliseconds 400
    $shell.SendKeys($Keys)
    Start-Sleep -Seconds 2
}

$process = Start-Process -FilePath (Join-Path $app $Exe) -WorkingDirectory $app -PassThru
$null = $process.Handle # keeps ExitCode readable after the exit
try {
    $window = $false
    for ($i = 0; $i -lt $Seconds; $i++) {
        Start-Sleep -Seconds 1
        $process.Refresh()
        if ($process.HasExited) { break }
        if ($process.MainWindowHandle -ne 0) { $window = $true }
    }
    Save-Screen (Join-Path $Out 'window.png')
    $log = Get-ChildItem (Join-Path $app 'user') -Recurse -File -Filter '*log*.txt' | Select-Object -First 1
    if ($log) { Copy-Item $log.FullName (Join-Path $Out 'log.txt') }

    if ($process.HasExited) { throw "The program ended after $i s with exit code $($process.ExitCode)" }
    if (-not $window) { throw "The program ran for $Seconds s without a window" }
    if (-not (Get-ChildItem (Join-Path $app 'user') -Recurse -File)) { throw 'Nothing was written to the portable user folder' }
    $new = @($roaming | Where-Object { (Test-Path $_) -and $_ -notin $before })
    if ($new) { throw "A portable copy wrote outside its folder: $($new -join ', ')" }
    Write-Host "Up for $Seconds s with the window `"$($process.MainWindowTitle)`""

    # The first question keeps the settings when it is closed. Then the home page and the settings.
    Send-Key '{ESC}'
    Save-Screen (Join-Path $Out 'home.png')
    Send-Key '^,'
    Start-Sleep -Seconds 2
    Save-Screen (Join-Path $Out 'settings.png')
    Send-Key '{ESC}'

    for ($i = 0; $i -lt 10 -and -not $process.HasExited; $i++) {
        $null = $process.CloseMainWindow()
        $null = $process.WaitForExit(2000)
        $process.Refresh()
    }
    $log = Get-ChildItem (Join-Path $app 'user') -Recurse -File -Filter '*log*.txt' | Select-Object -First 1
    if ($log) { Copy-Item $log.FullName (Join-Path $Out 'log.txt') }
    if (-not $process.HasExited) {
        Save-Screen (Join-Path $Out 'after-close.png')
        throw 'The program did not close within 20 s of being asked (see after-close.png)'
    }
    Write-Host "Closed with exit code $($process.ExitCode)"
    if ($process.ExitCode -ne 0) { throw "The program closed with exit code $($process.ExitCode)" }
} finally {
    if (-not $process.HasExited) { $process.Kill() }
}
