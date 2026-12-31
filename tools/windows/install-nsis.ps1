# SPDX-FileCopyrightText: Copyright 2026 Ember contributors
# SPDX-License-Identifier: GPL-3.0-or-later

# Unpacks the pinned NSIS release and exports makensis.exe's path as MAKENSIS for later steps.
$ErrorActionPreference = 'Stop'
$version = '3.13'
$sha256 = 'ba63dffc4410ee89193e1cb5a41989991bd77c61068da17e3156d136b7b0b3d8'
$zip = Join-Path $env:RUNNER_TEMP 'nsis.zip'
& curl.exe -fsSL --retry 5 --retry-delay 3 -o $zip "https://downloads.sourceforge.net/project/nsis/NSIS%203/$version/nsis-$version.zip"
if ($LASTEXITCODE -ne 0) { throw "Failed to download NSIS (curl exit $LASTEXITCODE)" }
if ((Get-FileHash -Algorithm SHA256 $zip).Hash -ne $sha256) { throw 'NSIS checksum mismatch' }
Expand-Archive -Force $zip -DestinationPath $env:RUNNER_TEMP
$makensis = Join-Path $env:RUNNER_TEMP "nsis-$version/makensis.exe"
& $makensis /VERSION
"MAKENSIS=$makensis" | Out-File -Append -Encoding utf8 $env:GITHUB_ENV
