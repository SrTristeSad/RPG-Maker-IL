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
$runtimeTemplate = Join-Path $Destination "runtime-template"
if (Test-Path $runtimeTemplate) { throw "Choose a fresh staging destination; runtime-template already exists." }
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
# Deploy a dedicated runtime-only template. Exporting never copies il_editor.exe,
# examples, editor plugins or the editor's folder.
New-Item -ItemType Directory -Path $runtimeTemplate -Force | Out-Null
$gameExe = Join-Path $runtimeTemplate "Game.exe"
Copy-Item (Join-Path $release "il_runtime.exe") $gameExe -Force
Get-ChildItem (Join-Path $installed "bin") -Filter *.dll -File | Copy-Item -Destination $runtimeTemplate -Force
& $deploy --release --no-translations --dir $runtimeTemplate $gameExe
if ($LASTEXITCODE -ne 0) { throw "Runtime windeployqt failed: $LASTEXITCODE" }
$gamePlugins = Join-Path $runtimeTemplate "platforms"
New-Item -ItemType Directory -Path $gamePlugins -Force | Out-Null
foreach ($name in @("qwindows.dll", "qoffscreen.dll")) {
    Copy-Item (Join-Path $QtRoot ("plugins/platforms/" + $name)) $gamePlugins -Force
}
$gameLicenses = Join-Path $runtimeTemplate "licenses"
New-Item -ItemType Directory -Path $gameLicenses -Force | Out-Null
# Keep original vcpkg copyright files byte-for-byte from the staged build.
if (Test-Path (Join-Path $Destination "licenses")) {
    Get-ChildItem (Join-Path $Destination "licenses") | Copy-Item -Destination $gameLicenses -Recurse -Force
}
# Preserve installed Qt notices when the particular Qt kit/installer supplies them.
$qtLicenseCandidates = @(
    (Join-Path $QtRoot "LICENSES"),
    (Join-Path $QtRoot "../../Licenses")
)
$qtIndex = 0
foreach ($candidate in $qtLicenseCandidates) {
    if (Test-Path $candidate -PathType Container) {
        $qtIndex++
        Copy-Item $candidate (Join-Path $gameLicenses ("Qt-installed-notices-" + $qtIndex)) -Recurse -Force
    }
}
Copy-Item (Join-Path $PSScriptRoot "runtime-dependencies.md") (Join-Path $gameLicenses "DEPENDENCIES.md") -Force
# ASCII LF, matching the shared core template version.
Set-Content -Path (Join-Path $runtimeTemplate "template-version.txt") -Value "RPG-Maker-IL Windows runtime template 1`n" -Encoding ascii -NoNewline
Write-Host "Staged $Destination and standalone export template"

