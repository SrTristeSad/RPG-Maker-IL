# RPG Maker IL — Windows runtime test dependencies

This portable test build is created from the runtime executable, not the editor.
It includes the dynamically linked runtime components selected by the Windows CI
build, with SDL3, SDL3_image (PNG), Lua, Qt 6 Core/Gui and their required libraries.
nlohmann/json is compiled into the core. The installed vcpkg copyright notices
(including transitive dependencies) are copied from the exact build installation.
When present, the installed Qt license documents are copied as well.

Upstream sources and license information:

- RPG Maker IL: https://github.com/SrTristeSad/RPG-Maker-IL
- SDL3: https://github.com/libsdl-org/SDL
- SDL3_image: https://github.com/libsdl-org/SDL_image
- Lua: https://www.lua.org/
- nlohmann/json: https://github.com/nlohmann/json
- Qt source and license information: https://www.qt.io/licensing/
  and https://download.qt.io/archive/qt/
- Dependency ports: https://github.com/microsoft/vcpkg

Art license documents and provenance from the project are copied separately into
`licenses/art/` by the exporter. Assets imported manually without a recorded
license require their own documentation.

This is an Alpha **test package**. Full dependency license/source compliance
(including Qt), redistribution rights for manually imported content, and
validation on a clean Windows installation remain release requirements.
A compatible Microsoft Visual C++ runtime may be necessary.
