# AGENTS.md

Guidance for AI coding agents and contributors working on the UNA Watch kernel: the firmware of
an STM32U5 (Cortex-M33) watch. It runs FreeRTOS, draws its own screens with TouchGFX, and loads
apps from `.uapp` files.

[README.md](README.md) covers building, installing and the repository layout. To write an app
rather than change the kernel, use the [UNA SDK](https://github.com/UNAWatch/una-sdk) and its
`AGENTS.md`.

## Never set the firmware version

The build derives the version from the nearest git tag. Crash reports are matched to releases by
version, so a custom build must not carry a release's version.

- **Don't create tags,** locally or in a fork. The build uses any tag it finds, whatever its name,
  so even a bookmark tag replaces the release number. Only the maintainers tag releases.
- **Don't set `BUILD_VERSION`.** It replaces the derived version. Only the release workflow sets it.
- **Commit before building.** Changes made directly on a release tag may not show in the
  version, so the build can pass for the release. After at least one commit it is, for example,
  `1.9.0-2-4160d10`, with `-dirty` if there are uncommitted changes.
- **If the version has no release number,** such as `4160d10-4160d10`, the clone has no tags. Run
  `git fetch --tags https://github.com/UNAWatch/una-kernel-public.git`. A shallow clone also needs
  `git fetch --unshallow`.
- **Build from a clone, not a linked `git worktree`.** The container mounts only the working
  directory, so it can't reach a worktree's git data, and the version becomes `0.0.0-dev`.

## Where things live

| Path | What it holds |
|---|---|
| `Software/Libs/Header/`, `Software/Libs/Source/` | The kernel's own code, in matching trees |
| `Software/Libs/Header/Interfaces/` | Interfaces to the drivers and components |
| `Software/Libs/Source/Application/Backend.cpp` | The backend, which connects the kernel's components |
| `Software/Libs/Source/Components/App/` | Loading and running apps, and the messages to and from them |
| `Software/App/TouchGFX-GUI/gui/` | Hand-written code for the kernel's screens |
| `Software/App/UnaWatch-CubeIDE/` | The STM32CubeIDE project, linker script and startup code |
| `SDK/` | The UNA SDK submodule: the interface shared with apps |
| `Tests/Host/` | Unit tests that run on a computer |

## Building and testing

- **Firmware:** use the Docker command in [README.md](README.md#building). It is an STM32CubeIDE
  managed build. The CMake project in `Tests/Host/` builds only the unit tests.
- **Host tests:** `cmake -S Tests/Host -B build-host -DCMAKE_BUILD_TYPE=Debug`, then
  `cmake --build build-host`, then `ctest --test-dir build-host --output-on-failure`. Add
  `-C Debug` to `ctest` on Windows with Visual Studio. They need the `SDK/` submodule, and the
  first configure downloads GoogleTest.
- **Adding a test:** list the new `*_test.cpp` in `Tests/Host/CMakeLists.txt`, and add any kernel
  source it needs to `KERNEL_LIB_SOURCES` there. Tests of SDK code belong in the SDK repository.
- **CI** runs the project check below, the firmware build and the host tests on every pull
  request. It doesn't build the kernel's GUI simulator.

## Traps

- **An unlisted source file is never compiled, and the build still succeeds.** The CubeIDE project
  links each file under `Software/Libs/` individually. Add a `<link>` to
  `Software/App/UnaWatch-CubeIDE/.project` for each new file, copying a neighbouring entry and
  matching the file name's case. `python3 Software/Utilities/Scripts/check_project_links.py`
  checks the `.c` and `.cpp` files; link headers too, so the IDE indexes them. A linked file is still
  skipped if an `excluding=` list in `.cproject` covers its path, and the script doesn't check that.
  After a build, check that the new file's `.o` exists: `Software/Libs/Source/X/Y.cpp` builds to
  `Software/App/UnaWatch-CubeIDE/Debug-STM32U5A5/Libs/Source/X/Y.o`.
- **The firmware build modifies tracked files:** `.project` and
  `.settings/org.eclipse.cdt.core.prefs` in `Software/App/UnaWatch-CubeIDE/`. Don't commit those
  changes. Commit your own `.project` links before building, because restoring the file discards
  them.
- **The GUI simulator lists its kernel sources separately.** When code in `gui/` starts to use a
  source file from `Software/Libs/`, add that file to both `simulator/gcc/Makefile` and
  `simulator/msvs/Application.vcxproj` in `Software/App/TouchGFX-GUI/`.
- **Never edit generated code:** `Software/App/TouchGFX-GUI/generated/`, the
  `Components/GUI/generated/` folders in `Software/Libs/`, and `TimeZoneData.cpp`, which
  `Software/Utilities/Scripts/time_zones/gen_time_zone_table.py` writes.
  Change the screens in TouchGFX Designer (`UnaWatchGUI.touchgfx`) and generate the code again.
- **What apps see is a binary interface.** Installed apps are already compiled against the message
  structures in `SDK/Libs/Header/SDK/Messages/` and the interfaces in
  `SDK/Libs/Header/SDK/Interfaces/`. Changing a message's size or layout, or an interface's
  virtual functions, can break them.
- **`SDK/` is a separate repository.** Send SDK changes as a pull request to
  [UNAWatch/una-sdk](https://github.com/UNAWatch/una-sdk). This repository records only which SDK
  commit it builds with. After switching branches, run `git submodule update --init --recursive`.
- **The vendor library is binary only.** `Software/ThirdParty/VendorLib/lib/libuna_vendor.a` can't
  be rebuilt from this repository. Its [README](Software/ThirdParty/VendorLib/README.md) describes
  the interface.
- **Saved settings must still load after an update.** When you change what a settings structure
  saves, keep loading files written by older versions: a missing key must leave a sensible default.
  Raise the structure's `kVersion` too, as `WatchSettingsLocal` does for each addition.

## Conventions

- **Language:** C++17.
- **Interfaces** have an `I` prefix: `IGps`, `IBle`.
- **Header guards:** `#ifndef NAME_HPP` style, with no leading underscores. Many existing headers
  have them; don't copy that into new files.
- **Formatting:** match the surrounding code. Don't run clang-format over existing files: the
  only `.clang-format` is the SDK's, and the kernel's code doesn't follow it.

## Pull requests

- **Branch from `main` and rebase onto it.** `main` has a linear history, and a check on each pull
  request tests whether it can be fast-forwarded.
- **Use Conventional Commit messages** (`feat(glances): ...`, `fix: ...`, `docs: ...`).
