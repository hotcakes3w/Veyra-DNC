<#
.SYNOPSIS
    Installs Veyra-DNC on top of an official Veyra 2.2.5 portable package, or puts the original files back.

.DESCRIPTION
    Veyra-DNC replaces three items of the official package's "app" folder (veyra_qml_ui.exe, qml\Veyra, shaders) and adds dovi.dll.
    Everything it replaces is first copied to "backup-before-veyra-dnc" next to Veyra.exe, so -Restore can undo it exactly.
    Use -WhatIf first to see what would happen without changing anything.

.PARAMETER VeyraFolder
    The extracted official Veyra 2.2.5 package: the folder that contains Veyra.exe and the "app" folder. Work on a COPY.

.PARAMETER PackageFolder
    The extracted Veyra-DNC package (the folder that contains veyra_qml_ui.exe, qml and shaders). Defaults to the folder of this script.

.PARAMETER Restore
    Puts the original files back from the backup.

.PARAMETER IgnoreVersion
    Skips the check that the official package is version 2.2.5 (not recommended: Veyra-DNC is built for 2.2.5 only).

.EXAMPLE
    .\Install-VeyraDNC.ps1 -VeyraFolder "D:\Veyra-2.2.5-NVIDIA-win64-portable" -PackageFolder "D:\Veyra-DNC-package" -WhatIf
    .\Install-VeyraDNC.ps1 -VeyraFolder "D:\Veyra-2.2.5-NVIDIA-win64-portable" -PackageFolder "D:\Veyra-DNC-package"
    .\Install-VeyraDNC.ps1 -VeyraFolder "D:\Veyra-2.2.5-NVIDIA-win64-portable" -Restore
#>
[CmdletBinding(SupportsShouldProcess = $true)]
param(
    [Parameter(Mandatory = $true)][string]$VeyraFolder,
    [string]$PackageFolder = $PSScriptRoot,
    [switch]$Restore,
    [switch]$IgnoreVersion
)
$ErrorActionPreference = 'Stop'
$expectedVersion = '2.2.5'

function Fail([string]$message) { throw "Veyra-DNC: $message" }

if (-not (Test-Path -LiteralPath $VeyraFolder -PathType Container)) { Fail "folder not found: $VeyraFolder" }
$VeyraFolder = (Resolve-Path -LiteralPath $VeyraFolder).Path
$app    = Join-Path $VeyraFolder 'app'
$backup = Join-Path $VeyraFolder 'backup-before-veyra-dnc'
$marker = Join-Path $app 'veyra-dnc.txt'

if (-not (Test-Path -LiteralPath (Join-Path $VeyraFolder 'Veyra.exe')) -or -not (Test-Path -LiteralPath (Join-Path $app 'veyra_qml_ui.exe'))) {
    Fail "this does not look like an extracted Veyra package (Veyra.exe or app\veyra_qml_ui.exe is missing in ${VeyraFolder})."
}
if (Get-Process -Name 'veyra_qml_ui', 'Veyra' -ErrorAction SilentlyContinue) { Fail 'close Veyra first, then run this script again.' }

# ------------------------------------------------------------------------------------------------ restore
if ($Restore) {
    if (-not (Test-Path -LiteralPath $backup -PathType Container)) { Fail "no backup found at ${backup}, nothing to restore." }
    $hadDovi = Test-Path -LiteralPath (Join-Path $backup 'dovi.dll')
    Copy-Item -LiteralPath (Join-Path $backup 'veyra_qml_ui.exe') -Destination $app -Force
    if (Test-Path -LiteralPath (Join-Path $app 'qml\Veyra')) { Remove-Item -LiteralPath (Join-Path $app 'qml\Veyra') -Recurse -Force }
    Copy-Item -LiteralPath (Join-Path $backup 'qml\Veyra') -Destination (Join-Path $app 'qml\Veyra') -Recurse -Force
    if (Test-Path -LiteralPath (Join-Path $app 'shaders')) { Remove-Item -LiteralPath (Join-Path $app 'shaders') -Recurse -Force }
    Copy-Item -LiteralPath (Join-Path $backup 'shaders') -Destination (Join-Path $app 'shaders') -Recurse -Force
    if ($hadDovi) { Copy-Item -LiteralPath (Join-Path $backup 'dovi.dll') -Destination $app -Force }
    elseif (Test-Path -LiteralPath (Join-Path $app 'dovi.dll')) { Remove-Item -LiteralPath (Join-Path $app 'dovi.dll') -Force }
    if (Test-Path -LiteralPath $marker) { Remove-Item -LiteralPath $marker -Force }
    if ($PSCmdlet.ShouldProcess($backup, 'rename the used backup')) {
        Rename-Item -LiteralPath $backup -NewName ('backup-before-veyra-dnc.restored-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
    }
    Write-Host 'Original files restored.' -ForegroundColor Green
    return
}

# ------------------------------------------------------------------------------------------------ install
if (-not $IgnoreVersion) {
    $versionFile = Join-Path $VeyraFolder 'current-version.txt'
    $version = ''
    if (Test-Path -LiteralPath $versionFile) { $version = ((Get-Content -LiteralPath $versionFile -TotalCount 1) | Out-String).Trim() }
    if (-not $version.StartsWith($expectedVersion)) {
        Fail "this package reports version '$version', Veyra-DNC is built for $expectedVersion only. Download the matching Veyra-DNC release (or use -IgnoreVersion at your own risk)."
    }
}
if (Test-Path -LiteralPath $backup) { Fail "a backup already exists at ${backup}. Run with -Restore first (or move that folder away) so the original files are never overwritten." }

# Find the Veyra-DNC files, even one folder level down.
if (-not (Test-Path -LiteralPath (Join-Path $PackageFolder 'veyra_qml_ui.exe'))) {
    $found = Get-ChildItem -LiteralPath $PackageFolder -Recurse -Filter 'veyra_qml_ui.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($found) { $PackageFolder = $found.DirectoryName }
}
foreach ($need in 'veyra_qml_ui.exe', 'qml\Veyra', 'shaders') {
    if (-not (Test-Path -LiteralPath (Join-Path $PackageFolder $need))) { Fail "the Veyra-DNC package is incomplete: '$need' not found in $PackageFolder" }
}

Write-Host "Official package : $VeyraFolder"
Write-Host "Veyra-DNC package: $PackageFolder"
Write-Host "Backup folder    : $backup"

if ($PSCmdlet.ShouldProcess($backup, 'back up the original files')) {
    New-Item -ItemType Directory -Path $backup | Out-Null
    New-Item -ItemType Directory -Path (Join-Path $backup 'qml') | Out-Null
    Copy-Item -LiteralPath (Join-Path $app 'veyra_qml_ui.exe') -Destination $backup -Force
    Copy-Item -LiteralPath (Join-Path $app 'qml\Veyra') -Destination (Join-Path $backup 'qml\Veyra') -Recurse -Force
    Copy-Item -LiteralPath (Join-Path $app 'shaders') -Destination (Join-Path $backup 'shaders') -Recurse -Force
    if (Test-Path -LiteralPath (Join-Path $app 'dovi.dll')) { Copy-Item -LiteralPath (Join-Path $app 'dovi.dll') -Destination $backup -Force }
}
if ($PSCmdlet.ShouldProcess($app, 'install Veyra-DNC')) {
    Copy-Item -LiteralPath (Join-Path $PackageFolder 'veyra_qml_ui.exe') -Destination $app -Force
    if (Test-Path -LiteralPath (Join-Path $PackageFolder 'dovi.dll')) { Copy-Item -LiteralPath (Join-Path $PackageFolder 'dovi.dll') -Destination $app -Force }
    Remove-Item -LiteralPath (Join-Path $app 'qml\Veyra') -Recurse -Force
    Copy-Item -LiteralPath (Join-Path $PackageFolder 'qml\Veyra') -Destination (Join-Path $app 'qml\Veyra') -Recurse -Force
    Copy-Item -Path (Join-Path $PackageFolder 'shaders\*') -Destination (Join-Path $app 'shaders') -Recurse -Force
    Set-Content -LiteralPath $marker -Value "Veyra-DNC is installed in this folder. Original files: $backup" -Encoding ASCII
    Write-Host 'Veyra-DNC installed. Start Veyra.exe (not veyra_qml_ui.exe). Do not use the built-in updater on this copy.' -ForegroundColor Green
}
