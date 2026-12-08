# Build
Windows x64: Visual Studio 2022 C++ workload, CMake 3.24+, and vcpkg.
From a Developer PowerShell with VCPKG_ROOT set:
```powershell
cmake -S . -B build -A x64 -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```
Launch build/Release/il_editor.exe. Qt and runtime DLLs must be available; for deployment use windeployqt and bundle the required SDL/Lua DLLs and licenses. Packaging is not implemented yet.

Dependency-free core test:
```sh
cmake -S . -B build-core -DIL_BUILD_DESKTOP=OFF
cmake --build build-core
ctest --test-dir build-core --output-on-failure
```
The initial editor opens an independent blank SDL runtime. No map editing, persistence, Lua game API, or MZ equivalence is claimed yet.
