# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

FOSI ("Swiss GIS knife") is a C++ wxWidgets desktop GIS application built on top of [vroomGIS](https://github.com/terranum-ch/vroomgis) (map viewer/TOC/display tools) and GDAL/OGR. It provides geology-oriented tools: plane intersection (PlInt), profiles, SLBL creation and DEM utilities.

## Build

Uses **Conan 2** (`CMakeToolchain` + `CMakeDeps`) and CMake ≥ 3.20, dependencies only from ConanCenter. See README.md for the full commands; in short, from the repo root:

```bash
conan install . --build=missing -s 'gdal/*:compiler.cppstd=gnu20' -s 'arrow/*:compiler.cppstd=gnu20'
cmake --preset conan-release
cmake --build --preset conan-release
```

- The `cppstd=gnu20` settings (`=20` with MSVC) are mandatory: the ConanCenter binaries of gdal/3.13.3 and arrow/26 are C++20, otherwise GDAL is "Invalid". FOSI itself is C++17. With MSVC also pass `-s sentry-native/*:compiler.cppstd=17` (`conan profile detect` defaults to C++14 there; sentry-native requires 17, see windows-build.yml).
- Goal of `conanfile.py`: use ConanCenter binaries as much as possible. Keep the default options of wxWidgets/GDAL, and pin direct dependencies (`geos`, `libcurl`) to the versions in gdal's graph: another version changes the package_id and forces a source build. `sentry-native` (and `libunwind` on Linux) is always built from sources (its binaries use zlib 1.3, wx/GDAL zlib 1.4). `libmount/*:shared=True` avoids a duplicate `crc32c` symbol between libgdal and libblkid on Linux.
- `layout()` builds in `cmake-build-<build_type>` (not `build/`, which holds CMake scripts). `generate()` copies PROJ/GDAL data and `crashpad_handler` into `cmake-build-<type>/bin` (into `Fosi.app/Contents` on macOS). Run the app after sourcing `generators/conanrun.sh`.
- Debug-symbol builds: `-s build_type=Release -s '&:build_type=RelWithDebInfo'` (deps stay Release binaries) and the `conan-relwithdebinfo` presets; with Visual Studio the configure preset is `conan-default`.
- **Sentry CLI v4 (command `sentry`, not the v3 `sentry-cli` syntax) is required at configure time** (`pipx install sentry-cli`); CMake fails with FATAL_ERROR otherwise. A POST_BUILD step runs `sentry debug-files upload --include-sources` on `bin/` (org/project via `SENTRY_ORG`/`SENTRY_PROJECT`). Auth: `sentry auth login` locally, `SENTRY_AUTH_TOKEN` GitHub secret in CI — never put a token in the repo. For a local build without upload: `-DSENTRY_CLI_NAME=/usr/bin/true`.
- vroomGIS is fetched with `FetchContent` at a pinned commit (`VROOMGIS_GIT_TAG` in `CMakeLists.txt`) and built with `BUILD_VROOMGIS_WITH_CONAN=ON`; bump that hash to update it. Its images are accessed through `vrBitmaps` (`vrbitmaps.h`).
- `build/version.cmake` generates `version.h` in the build dir from git (`GIT_REV`, `GIT_NUMBER` = commit count is the patch version). Needs a git checkout with history (CI uses `fetch-depth: 0`).
- Sources and headers are listed explicitly in `SRC_FILES` / `HEAD_FILES` in `CMakeLists.txt` (no glob): add new files there.
- CI: `.github/workflows/{linux,osx,windows}-build.yml` (Ubuntu 24.04/gcc 13, macOS 15/apple-clang 17, Windows 2022/msvc 194 — the compilers of the ConanCenter binaries). macOS and Windows build RelWithDebInfo and package with CPack (DMG / ZIP), attached to GitHub releases.

## Tests

GoogleTest (`gtest/1.16.0`, a Conan `test_requires`; 1.16 is the last version accepting the C++14 that MSVC profiles default to). `test/` builds `FosiTests` (option `FOSI_BUILD_TESTS`, ON by default) into `cmake-build-<type>/test`, not `bin` (packaged, uploaded to Sentry). It recompiles the UI-free sources (`plintoperation.cpp`, `profileoperation.cpp`, `core/*.cpp`) instead of linking the app; a new tested source must be added to `test/CMakeLists.txt`. `test_main.cpp` initialises wxWidgets base (`wxInitializer`) and GDAL (`GDALAllRegister`, DEMs are built with the `MEM` driver). Run with `ctest --preset conan-<type> --output-on-failure` (also run in the 3 CI workflows).

## Formatting

`.clang-format`: Google-based, 4-space indent, 120 columns, left pointer alignment. Older files don't follow it consistently; format only the code you touch.

## Architecture

- `app.cpp` — `wxApp` entry: creates the `wxFileConfig`, starts the telemetry (`Telemetry::Start()` in `OnInit`, `Stop()` in `OnExit`), creates `Frame`.
- `telemetry.cpp/.h` — Sentry (DSN, release `Fosi@MAJOR.MINOR.GIT_NUMBER`, database in `GetUserDataDir()/.sentry-native`, environment `development` in Debug). Driven by the preferences (config section `TELEMETRY`, "Telemetry" tab): crash reports on → crashpad backend; usage statistics only → no crash backend (`sentry_options_set_backend(NULL)`); both off → Sentry not started. Uploads need user consent, revoked to stop crash reports at runtime (crashpad survives `sentry_close()` on macOS). With usage statistics a random installation id (`TELEMETRY/INSTALLATION_ID`) is the Sentry user and a session (Release Health) is started manually at each start, after the user is set (automatic session tracking is off; no session without usage statistics, none started by `ApplySettings()`).
- `framemain.cpp/.h` — `Frame` is the hub: initializes logging in its constructor, builds menus/toolbar, owns the vroomGIS objects (`vrLayerManager`, `vrViewerLayerManager`, `vrViewerDisplay`, `vrViewerTOCTree`, `vrShapeEditor`), and dispatches everything via a static wx `EVT_*` event table. Map tool actions come back as vroomGIS events (`vrEVT_TOOL_ZOOM`, `vrEVT_TOOL_EDIT`, …). Menu IDs are constants at the top of `framemain.h`.
- Feature dialogs are opened from `Frame` and receive the layer/viewer managers:
  - **Plane intersection**: `plint_dlg` (UI, non-modal, found by `PLINT_DIALOG_NAME`) → `PlIntOperation` (geometry: plane fit from 3 points on a DEM, intersection lines) + `PlIntViewerOverlay` (drawing on the display, registered by `PLINT_OVERLAY_NAME`) + `PlIntToolEdit` (a `vrDisplayTool` handling mouse clicks).
  - **Profiles**: `profile_dlg` (UI), `profileoperation` (`ProfileOperation`; `ExportProfiles` writes the profiles of raster layers to XLSX — GDAL `XLSX` driver, one sheet per raster — or CSV — `;`, UTF-8 BOM, one row per point — chosen by the file extension; testable without UI), `profileview_dlg`.
  - **SLBL**: `createslbl_dlg`.
- `src/core/` — standalone GDAL-based DEM algorithms (`demFit`, plane fitting, masks; `wildmagic.cpp` math), C-style code independent of wx UI. `demFit` is a Jacobi scheme: two buffers swapped after each iteration, rows computed in parallel with OpenMP (`find_package(OpenMP)`, optional; `llvm-openmp` from Conan with apple-clang, static) — the result must not depend on the thread count (`DemFitSLBL.ResultOfAKnownSurface`). NoData pixels and their neighbours stay fixed. Cancellation returns `DEMFIT_CANCELLED` without writing. Benchmark: `FosiTests --gtest_also_run_disabled_tests --gtest_filter='*Benchmark*'` (`FOSI_BENCH_SIZE`, `OMP_NUM_THREADS`), use a Release build. Some files there use CRLF line endings: keep them.
- `update.cpp` — web update check (`WebUpdateThread`, info bar).
- `resources/*.fbp` — wxFormBuilder projects that were the origin of some dialog layouts; generated code was copied by hand into the `_CreateControls()` methods, so edit the C++ directly.
- `art/` — icons and toolbar SVGs; `build/cpack_installer.cmake` — CPack installers; `build/custominfo.plist` — macOS bundle plist.
