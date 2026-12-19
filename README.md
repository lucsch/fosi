# FOSI

Swiss GIS knife

![](art/fosi_logo.svg)

## Building

FOSI uses [Conan 2](https://conan.io) and [CMake](https://cmake.org). wxWidgets 3.3.4, GDAL 3.13.3
and their dependencies come as prebuilt binaries from ConanCenter. From the repository root:

```bash
conan install . --build=missing -s 'gdal/*:compiler.cppstd=gnu20' -s 'arrow/*:compiler.cppstd=gnu20'
cmake --preset conan-release
cmake --build --preset conan-release
```

With MSVC, use `compiler.cppstd=20` instead of `gnu20`: the ConanCenter binaries of GDAL 3.13.3 and
Arrow 26 are built in C++20, without these settings GDAL is reported as invalid. FOSI stays in C++17.
Also add `-s 'sentry-native/*:compiler.cppstd=17'` with MSVC: `conan profile detect` sets C++14 there,
and sentry-native (built from sources) requires C++17.
On Linux, add `-c tools.system.package_manager:mode=install -c tools.system.package_manager:sudo=True`
so that Conan installs the required system packages.

For a build with debug symbols, use `-s build_type=Release -s '&:build_type=RelWithDebInfo'` (FOSI in
RelWithDebInfo, the dependencies stay the Release binaries from ConanCenter) and the `conan-relwithdebinfo`
presets (with Visual Studio, configure with the `conan-default` preset).

`sentry-native` is built from sources by `--build=missing`: its ConanCenter binaries use zlib 1.3, while
wxWidgets and GDAL use zlib 1.4.

[Sentry CLI](https://cli.sentry.dev) v4 (command `sentry`, installed with `pipx install sentry-cli`) is
required: every build uploads the debug files and sources of `bin` to the Sentry project `terranum/fosi`.
Log in once with `sentry auth login`; in CI the token comes from the `SENTRY_AUTH_TOKEN` secret.
For a build without upload, configure with `-DSENTRY_CLI_NAME=/usr/bin/true`.

Unit tests (GoogleTest) are built with the application; run them with
`ctest --preset conan-release --output-on-failure` (or `conan-relwithdebinfo`, `conan-debug`). Disable
them with `-DFOSI_BUILD_TESTS=OFF`.

The build goes to `cmake-build-<type>`, the executable, `crashpad_handler` and the PROJ / GDAL data
(`share/proj`, `share/gdal`) to its `bin` folder. To run FOSI from there, first source
`cmake-build-<type>/generators/conanrun.sh` (sets `GDAL_DATA` and `PROJ_DATA`).

With [Zed](https://zed.dev), `.zed/tasks.json` provides tasks (`task: spawn`) to install the dependencies,
build and run FOSI in Debug and Release, and `.zed/debug.json` debugger configurations (`debugger: start`,
CodeLLDB) for FOSI. Without Sentry CLI, they build without uploading to Sentry.
