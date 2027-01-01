# SPDX-FileCopyrightText: Copyright 2026 Ember contributors
# SPDX-License-Identifier: GPL-3.0-or-later

# Installs, updates and uninstalls with the real setup on a build runner: the files are the zip's,
# a player's data survives an update and an uninstall, and a folder with other files is refused.
param(
    [Parameter(Mandatory)] [string]$Setup,
    [Parameter(Mandatory)] [string]$Zip,
    [Parameter(Mandatory)] [string]$Exe,
    [Parameter(Mandatory)] [string]$Out
)
$ErrorActionPreference = 'Stop'
if ($env:CI -ne 'true') { throw 'This installs and removes Ember for the current user: only for a build runner.' }

New-Item -ItemType Directory -Force $Out | Out-Null
$Setup = (Resolve-Path $Setup).Path
$root = Join-Path ([IO.Path]::GetTempPath()) ("ember-setup-" + [guid]::NewGuid().ToString('N'))
$key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Ember'
$desktop = Join-Path ([Environment]::GetFolderPath('Desktop')) 'Ember.lnk'
$start = Join-Path ([Environment]::GetFolderPath('Programs')) 'Ember.lnk'

function Assert([bool]$Condition, [string]$What) {
    if (-not $Condition) { throw "Failed: $What" }
    Write-Host "ok: $What"
}
function Invoke-Setup([string]$Path, [string]$Arguments) {
    $process = Start-Process $Path -ArgumentList $Arguments -PassThru
    $null = $process.Handle
    if (-not $process.WaitForExit(120000)) { $process.Kill(); throw "$Path did not finish" }
    $process.ExitCode
}
function Get-Files([string]$Folder) {
    $base = (Resolve-Path $Folder).Path.TrimEnd('\') + '\'
    Get-ChildItem $base -Recurse -File | ForEach-Object {
        '{0} {1}' -f $_.FullName.Substring($base.Length), (Get-FileHash $_.FullName).Hash
    } | Sort-Object
}

# NSIS wants /D= last and without quotes; the folder has no spaces here.
$portable = Join-Path $root 'portable'
Assert ((Invoke-Setup $Setup "/S /PORTABLE /NODESKTOP /D=$portable") -eq 0) 'a silent portable setup ends well'
Assert (Test-Path (Join-Path $portable $Exe)) 'the program is there'
Assert (Test-Path (Join-Path $portable 'user')) 'a portable Ember has its user folder'
Assert (-not (Test-Path $desktop)) 'no desktop shortcut when none is wanted'
Assert (Test-Path $start) 'the start menu has Ember'
Assert ((Get-ItemProperty $key).InstallLocation -eq $portable) 'Windows lists it under the right folder'

Expand-Archive $Zip -DestinationPath (Join-Path $root 'zip')
$extra = Compare-Object (Get-Files (Join-Path $root 'zip')) (Get-Files $portable) | ForEach-Object { "$($_.SideIndicator) $($_.InputObject)" }
$extra = @($extra | Where-Object { $_ -notmatch '^=> (uninstall|Uninstall)[^\\]*\.exe ' })
Assert ($extra.Count -eq 0) "the setup installs the zip's files: $($extra -join '; ')"

# A player's data, then an update over it.
$save = Join-Path $portable 'user\nand\save.bin'
New-Item -ItemType Directory (Split-Path $save) -Force | Out-Null
Set-Content $save 'a save'
Assert ((Invoke-Setup $Setup "/S /NODESKTOP /D=$portable") -eq 0) 'an update over it ends well'
Assert ((Get-Content $save) -eq 'a save') 'the update keeps the saves'

# A folder that belongs to something else.
$foreign = Join-Path $root 'foreign'
New-Item -ItemType Directory $foreign | Out-Null
Set-Content (Join-Path $foreign 'mine.txt') 'mine'
Assert ((Invoke-Setup $Setup "/S /NODESKTOP /D=$foreign") -eq 2) 'a folder with other files is refused'
Assert (@(Get-ChildItem $foreign).Count -eq 1) 'and nothing was put into it'

# Uninstall. _?= keeps the uninstaller in place, so its end can be awaited.
$uninstaller = Get-ChildItem $portable -File -Filter 'uninstall*.exe' | Select-Object -First 1
Assert ($null -ne $uninstaller) 'there is an uninstaller'
Assert ((Invoke-Setup $uninstaller.FullName "/S _?=$portable") -eq 0) 'a silent uninstall ends well'
Assert (-not (Test-Path (Join-Path $portable $Exe))) 'the program is gone'
Assert ((Get-Content $save) -eq 'a save') 'the saves are still there'
Assert (-not (Test-Path $key)) 'Windows no longer lists it'
Assert (-not (Test-Path $start)) 'the start menu entry is gone'

# A look at the pages.
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$shell = New-Object -ComObject WScript.Shell
$process = Start-Process $Setup -ArgumentList "/D=$(Join-Path $root 'shown')" -PassThru
try {
    foreach ($page in 1..4) {
        Start-Sleep -Seconds $(if ($page -eq 3) { 12 } else { 4 })
        $area = [System.Windows.Forms.SystemInformation]::VirtualScreen
        $bitmap = New-Object System.Drawing.Bitmap $area.Width, $area.Height
        $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
        $graphics.CopyFromScreen($area.Location, [System.Drawing.Point]::Empty, $area.Size)
        $bitmap.Save((Join-Path $Out "setup-$page.png"))
        $graphics.Dispose(); $bitmap.Dispose()
        if ($page -lt 3) { $null = $shell.AppActivate('Ember'); $shell.SendKeys('{ENTER}') }
    }
} catch {
    Write-Host "::warning::No pictures of the setup: $_"
} finally {
    if (-not $process.HasExited) { $process.Kill() }
}
