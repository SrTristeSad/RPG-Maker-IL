param(
    [string]$BuildDir = "build",
    [string]$Configuration = "Release",
    [string]$Destination = "dist/RPG-Maker-IL",
    [string]$QtRoot = $env:QT_ROOT_DIR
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

if (!$QtRoot) { throw "Set QT_ROOT_DIR to the prebuilt Qt MSVC installation." }
$deploy = Join-Path $QtRoot "bin/windeployqt.exe"
if (!(Test-Path $deploy)) { throw "Qt deployment tool not found: $deploy" }
& $deploy --release --no-translations --dir $Destination (Join-Path $Destination "il_editor.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed: $LASTEXITCODE" }
$plugins = Join-Path $Destination "platforms"
New-Item -ItemType Directory -Path $plugins -Force | Out-Null
foreach ($name in @("qwindows.dll", "qoffscreen.dll")) {
    $plugin = Join-Path $QtRoot ("plugins/platforms/" + $name)
    if (!(Test-Path $plugin)) { throw "Qt platform plugin missing: $name" }
    Copy-Item $plugin $plugins -Force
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
$exampleDir = Join-Path $Destination "examples"
New-Item -ItemType Directory -Path $exampleDir -Force | Out-Null
$exampleSource = Join-Path $PSScriptRoot "../examples"
Copy-Item (Join-Path $exampleSource "vale-das-aguas.ilproject") $exampleDir -Force
Copy-Item (Join-Path $exampleSource "README.md") $exampleDir -Force
Copy-Item (Join-Path $exampleSource "licenses") $exampleDir -Recurse -Force
Write-Host "Staged $Destination"

