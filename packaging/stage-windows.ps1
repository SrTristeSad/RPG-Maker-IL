param(
    [string]$BuildDir = "build",
    [string]$Configuration = "Release",
    [string]$Destination = "dist/RPG-Maker-IL"
)
$ErrorActionPreference = "Stop"
$release = Join-Path $BuildDir $Configuration
$installed = Join-Path $BuildDir "vcpkg_installed/x64-windows"
if (!(Test-Path $release) -or !(Test-Path $installed)) {
    throw "Missing Release build or vcpkg installation."
}
New-Item -ItemType Directory -Path $Destination -Force | Out-Null
foreach ($name in @("il_editor.exe", "il_runtime.exe")) {
    Copy-Item (Join-Path $release $name) $Destination -Force
}
Get-ChildItem (Join-Path $installed "bin") -Filter *.dll -File | Copy-Item -Destination $Destination -Force
Get-ChildItem $release -Filter *.dll -File | Copy-Item -Destination $Destination -Force

$plugins = Join-Path $Destination "platforms"
New-Item -ItemType Directory -Path $plugins -Force | Out-Null
foreach ($name in @("qwindows.dll", "qoffscreen.dll")) {
    $plugin = Get-ChildItem $installed -Recurse -File -Filter $name |
        Where-Object { $_.DirectoryName -notmatch '[\\/]debug[\\/]' -and $_.Directory.Name -eq "platforms" } |
        Select-Object -First 1
    if (!$plugin) { throw "Qt platform plugin missing: $name" }
    Copy-Item $plugin.FullName $plugins -Force
}
# Preserve the installed dependency copyright notices in the test bundle.
Get-ChildItem (Join-Path $installed "share") -Directory | ForEach-Object {
    $notice = Join-Path $_.FullName "copyright"
    if (Test-Path $notice) {
        $target = Join-Path $Destination ("licenses/" + $_.Name)
        New-Item -ItemType Directory -Path $target -Force | Out-Null
        Copy-Item $notice $target -Force
    }
}
Write-Host "Staged $Destination"
