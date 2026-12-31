# SPDX-FileCopyrightText: Copyright 2026 Ember contributors
# SPDX-License-Identifier: GPL-3.0-or-later

# Run by installer.nsi while makensis compiles it. Writes the package's file list as an NSIS macro,
# so the uninstaller deletes exactly the files the installer brought, by name, and nothing else.
param(
    [Parameter(Mandatory)][string]$Bin,
    [Parameter(Mandatory)][string]$Version,
    [Parameter(Mandatory)][string]$Out
)
$ErrorActionPreference = 'Stop'
trap { [Console]::Error.WriteLine("installer-files.ps1: $_"); exit 1 }

if ($Version -notmatch '^\d+\.\d+(\.\d+)?$') { throw "PRODUCT_VERSION must look like 1.0 or 1.0.1, not '$Version'" }
$fileVersion = $Version
while (($fileVersion -split '\.').Count -lt 4) { $fileVersion += '.0' }

$root = (Resolve-Path -LiteralPath $Bin).ProviderPath.TrimEnd('\')
foreach ($need in 'ember.exe', 'LICENSE.txt', 'LICENSES\Fritchii-Additional-Terms.txt') {
    if (-not (Test-Path -LiteralPath "$root\$need" -PathType Leaf)) { throw "'$need' is missing from $root" }
}
$items = Get-ChildItem -LiteralPath $root -Recurse -Force
# The uninstaller must never have a player's data in its list, and recipes must not be shipped.
$banned = $items | Where-Object {
    $_.Name -like '*.nx2recipe' -or $_.Name -like '*.keys' -or
    ($_.PSIsContainer -and $_.Parent.FullName -eq $root -and $_.Name -in 'user', 'update-old', 'update-staging')
}
if ($banned) { throw "Must not be in the package: $($banned.FullName -join ', ')" }

function ConvertTo-NsisPath([IO.FileSystemInfo]$item) {
    $relative = $item.FullName.Substring($root.Length + 1)
    if ($relative -match '["`]') { throw "Unsupported file name: $relative" }
    $relative.Replace('$', '$$')
}

$lines = [Collections.Generic.List[string]]::new()
$lines.Add("!define EMBER_FILE_VERSION `"$fileVersion`"")
$switches = $items | Where-Object { $_.FullName -eq "$root\nx2_switches.txt" }
if ($switches) { $lines.Add("!define EMBER_SWITCHES_SIZE $($switches.Length)") }
$lines.Add('!macro EMBER_DELETE_FILES ROOT')
foreach ($file in $items | Where-Object { -not $_.PSIsContainer -and $_.Name -ne 'nx2_switches.txt' } | Sort-Object FullName) {
    $lines.Add("  Delete `"`${ROOT}\$(ConvertTo-NsisPath $file)`"")
}
# Without /r: a folder that holds anything else stays. Subfolders first.
foreach ($folder in $items | Where-Object PSIsContainer | Sort-Object { $_.FullName.Length } -Descending) {
    $lines.Add("  RMDir `"`${ROOT}\$(ConvertTo-NsisPath $folder)`"")
}
$lines.Add('!macroend')
[IO.File]::WriteAllLines($Out, $lines, [Text.UTF8Encoding]::new($true))
