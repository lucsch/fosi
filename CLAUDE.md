# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

FOSI ("Swiss GIS knife") is a C++ wxWidgets desktop GIS application built on top of [vroomGIS](https://github.com/terranum-ch/vroomgis) (map viewer/TOC/display tools) and GDAL/OGR. It provides geology-oriented tools: plane intersection (PlInt), profiles, SLBL creation and DEM utilities.

## Build

Uses **Conan 1.x** (legacy `from conans import ConanFile`, `cmake` generator — not Conan 2) plus CMake ≥ 3.18. Build out of source in `bin/` (the directory CI uses):

```bash
mkdir bin && cd bin
conan install .. --build=missing      # CI on Linux also passes --build=gtk
conan build ..                        # runs cmake configure + build (and install on macOS)
```

- Conan profile on Linux must use `compiler.libcxx=libstdc++11`. wxWidgets and GDAL come from the `gitlab` remote (`conan remote add gitlab https://gitlab.com/api/v4/packages/conan`), packages `@terranum-conan+.../stable`.
- `CMakeLists.txt` includes `${CMAKE_BINARY_DIR}/conanbuildinfo.cmake`, so plain `cmake` only works in a build dir where `conan install` has already run.
- **`sentry-cli` is required at configure time** (`pipx install sentry-cli`); CMake fails with FATAL_ERROR otherwise. A POST_BUILD step uploads debug files/sources to Sentry on every build.
- vroomGIS is fetched with `FetchContent` at a pinned commit (`VROOMGIS_GIT_TAG` in `CMakeLists.txt`); bump that hash to update it.
- `build/version.cmake` generates `version.h` in the build dir from git (`GIT_REV`, `GIT_NUMBER` = commit count is the patch version). Needs a git checkout with history (CI uses `fetch-depth: 0`).
- Sources are globbed (`src/*.cpp`, `art/*.cpp`) — re-run CMake after adding files.
- Conan `imports()` copies shared libs, PROJ data (`share/proj`, `proj.db`) and `crashpad_handler` next to the binary; at runtime `PROJ_LIB` may need to point to `bin/share/proj`.
- CI: `.github/workflows/{linux,osx,windows}-build.yml` (push-triggered, Release).

## Tests

Unit tests are currently **disabled** (test step commented out in CI and conanfile). `test/build/CMakeLists.txt` is a legacy CxxTest setup (`test/src/test_plint.h`, testing `PlIntOperation` only) and is not wired into the main CMake build.

## Formatting

`.clang-format`: Google-based, 4-space indent, 120 columns, left pointer alignment. Older files don't follow it consistently; format only the code you touch.

## Architecture

- `app.cpp` — `wxApp` entry; creates `Frame`.
- `framemain.cpp/.h` — `Frame` is the hub: initializes Sentry (DSN, release `Fosi@MAJOR.MINOR.GIT_NUMBER`) and logging in its constructor, builds menus/toolbar, owns the vroomGIS objects (`vrLayerManager`, `vrViewerLayerManager`, `vrViewerDisplay`, `vrViewerTOCTree`, `vrShapeEditor`), and dispatches everything via a static wx `EVT_*` event table. Map tool actions come back as vroomGIS events (`vrEVT_TOOL_ZOOM`, `vrEVT_TOOL_EDIT`, …). Menu IDs are constants at the top of `framemain.h`.
- Feature dialogs are opened from `Frame` and receive the layer/viewer managers:
  - **Plane intersection**: `plint_dlg` (UI, non-modal, found by `PLINT_DIALOG_NAME`) → `PlIntOperation` (geometry: plane fit from 3 points on a DEM, intersection lines) + `PlIntViewerOverlay` (drawing on the display, registered by `PLINT_OVERLAY_NAME`) + `PlIntToolEdit` (a `vrDisplayTool` handling mouse clicks).
  - **Profiles**: `profile_dlg` (`ProfileOperation`, exports through `Excel`), `profileview_dlg`.
  - **SLBL**: `createslbl_dlg`.
- `src/core/` — standalone GDAL-based DEM algorithms (`demFit`, plane fitting, masks; `wildmagic.cpp` math), C-style code independent of wx UI.
- `update.cpp` — web update check (`WebUpdateThread`, info bar).
- `resources/*.fbp` — wxFormBuilder projects that were the origin of some dialog layouts; generated code was copied by hand into the `_CreateControls()` methods, so edit the C++ directly.
- `art/` — icons and toolbar SVGs; `build/cpack_installer.cmake` — CPack installers; `build/custominfo.plist` — macOS bundle plist.
