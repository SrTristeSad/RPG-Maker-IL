# Standalone Windows game export (Alpha)

The editor's **File > Export Windows Game...** action asks for a parent directory
and a new folder name. Use a packaged Windows build containing the
`runtime-template/` directory produced by `packaging/stage-windows.ps1`.
Set a valid player start first. The export uses the current document and map
editing histories, including unsaved changes. It does not modify or save the
editor project, clear its dirty state, or copy any existing save slots.

Example output:

```
MyGame/
  Game.exe                       standalone runtime
  game.ilproject                 maps, events, database, embedded assets
  template-version.txt           compatible template marker
  *.dll                          runtime dependencies
  platforms/                     Qt platform plugins
  licenses/
    DEPENDENCIES.md
    ...                          installed dependency copyright notices
    art/
      ART-CREDITS.txt            library, author, license, source, archive hash
      001/001-CREDITOS.md        original license document bytes
      ...
  saves/                         new slot1.json ... slot3.json when saved
  PLAY.txt
```

Double-click Game.exe; the game opens on its own title screen rather than the
editor's playtest mode. The runtime finds game.ilproject alongside its executable
independently of the current working directory. F8's debug battle shortcut is
disabled for ordinary standalone launches. Keep the entire folder together.
Saves are stored relative to the game directory; it must be writable. No editor
or creation library is required to play.

Existing destination folders are rejected, including empty folders. The core
validates references and player start, rejects incompatible or contaminated
runtime templates, stages files in a temporary sibling, and renames the completed
folder. Failure cleans up the staging folder; concurrent exports to the same
destination are not supported. It does not encrypt game data or provide an installer.

CTest `game_export` validates export contents, original project equality, license
bytes, blocked starts, failure cleanup, save location and existing-file protection.
Windows CI invokes the real editor exporter, including an unsaved map edit, and
launches Game.exe in a different working directory with --smoke-export. The
workflow uploads the exported example independently of the editor test bundle.

Before public distribution, verify dependency/source compliance and clean-machine
compatibility. This is not a signed installer or verified Windows 10 manual test.
