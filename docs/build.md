# Build and smoke tests
Windows x64: Visual Studio 2022 C++ workload, CMake 3.24+, vcpkg, and a prebuilt Qt 6.8.3 MSVC2022 x64 installation. Set QT_ROOT_DIR to the Qt kit directory (the directory containing bin and lib).
From a Developer PowerShell with VCPKG_ROOT and QT_ROOT_DIR set:
```powershell
cmake -S . -B build -A x64 "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows "-DCMAKE_PREFIX_PATH=$env:QT_ROOT_DIR"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
./packaging/stage-windows.ps1
```
Launch dist/RPG-Maker-IL/il_editor.exe. The Game menu or F12 starts the independent runtime. Esc closes the runtime.
The stage script uses windeployqt for the prebuilt Qt installation, then collects platform plugins and vcpkg dependency notices. Qt license/source compliance must still be completed before public release. The CI smoke tests load the packaged applications; the runtime uses SDL dummy video and software rendering, and the editor uses Qt offscreen. This does not replace visual testing on a real Windows desktop.
On a successful Windows job, the Actions artifact RPG-Maker-IL-Windows-x64-test contains the test bundle. It is not a release installer. A compatible Microsoft VC++ redistributable may still be required. Full third-party license compliance and clean-machine validation remain pending.

Core test (requires nlohmann-json 3.11+, no Qt/SDL/Lua):
```sh
sudo apt-get install nlohmann-json3-dev # Debian/Ubuntu
cmake -S . -B build-core -DIL_BUILD_DESKTOP=OFF
cmake --build build-core
ctest --test-dir build-core --output-on-failure
```
Project creation, opening and saving are connected to the editor File menu. The editor smoke test exercises a temporary project's save/load round trip and failure handling. The initial graphical map workspace is connected to the core and uses placeholder tiles; see map-workspace.md. Lua game API and MZ equivalence are not implemented.

The runtime now requires SDL3_image with its PNG feature (included in vcpkg.json). Windows staging already copies dependency DLLs and notices. The runtime smoke test decodes a generated PNG and renders a diagnostic map with movement.


The staged Windows build also includes a separate runtime-only export template.
See [Standalone Windows game export](game-export.md). Use a fresh staging destination
when rebuilding the template. CI exports and smoke-tests the example as a separate
`Vale-das-Aguas-Windows-x64-test` artifact.
