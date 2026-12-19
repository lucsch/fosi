import os

from conan import ConanFile
from conan.tools.cmake import CMake, CMakeToolchain
from conan.tools.files import copy


class Fosi(ConanFile):
    name = "fosi"
    settings = "os", "compiler", "build_type", "arch"
    generators = "CMakeDeps"
    default_options = {
        # Linux: the static libblkid (libmount) and libgdal both define crc32c
        "libmount/*:shared": True,
    }

    def requirements(self):
        # wxWidgets, GDAL and their dependencies are prebuilt binaries from ConanCenter:
        # keep their default options, otherwise Conan has to build them from sources.
        # The ConanCenter binaries of gdal/3.13.3 (and arrow/26) are built in C++20: pass
        # "-s gdal/*:compiler.cppstd=gnu20 -s arrow/*:compiler.cppstd=gnu20" ("=20" with MSVC,
        # plus "-s sentry-native/*:compiler.cppstd=17" as MSVC defaults to C++14), see README.md.
        self.requires("wxwidgets/3.3.4")
        self.requires("gdal/3.13.3")

        # Used directly by FOSI (update.cpp, frameabout.cpp). Versions from the graph of
        # gdal/3.13.3, to keep the ConanCenter binaries.
        self.requires("geos/3.12.0")
        self.requires("libcurl/8.23.0")

        # Crash reporting, crashpad backend (crashpad_handler is part of this package).
        # The ConanCenter binaries of sentry-native are built with zlib/1.3 while wxWidgets
        # and GDAL use zlib/1.4: sentry-native (and libunwind on Linux) are built from
        # sources with --build=missing.
        self.requires("sentry-native/0.16.8")

        # OpenMP runtime for the parallel SLBL loop (src/core/demutilfns.cpp): apple-clang has none,
        # gcc (libgomp) and MSVC (vcomp) provide their own.
        if self.settings.compiler == "apple-clang":
            self.requires("llvm-openmp/20.1.6")

    def build_requirements(self):
        # Unit tests (test/, CMake option FOSI_BUILD_TESTS). 1.16 is the last version
        # supporting C++14, the default cppstd that "conan profile detect" sets for MSVC.
        self.test_requires("gtest/1.16.0")

    def layout(self):
        # One folder per build type: cmake-build-release, cmake-build-debug
        # ("build/" already contains CMake scripts of the project).
        build_type = str(self.settings.build_type).lower()
        self.folders.source = "."
        self.folders.build = f"cmake-build-{build_type}"
        self.folders.generators = os.path.join(self.folders.build, "generators")

    def generate(self):
        CMakeToolchain(self).generate()

        bin_dir = os.path.join(self.build_folder, "bin")
        if self.settings.os == "Macos":
            share_dir = os.path.join(bin_dir, "Fosi.app", "Contents", "share")
            handler_dir = os.path.join(bin_dir, "Fosi.app", "Contents", "MacOS")
        else:
            share_dir = os.path.join(bin_dir, "share")
            handler_dir = bin_dir

        # PROJ (proj.db) and GDAL data next to the executable
        proj_res = os.path.join(self.dependencies["proj"].package_folder, "res")
        copy(self, "*", proj_res, os.path.join(share_dir, "proj"))
        gdal_res = os.path.join(self.dependencies["gdal"].package_folder, "res")
        copy(self, "*", gdal_res, share_dir)

        # crashpad handler, started by sentry at runtime
        sentry_bin = os.path.join(self.dependencies["sentry-native"].package_folder, "bin")
        copy(self, "crashpad_handler*", sentry_bin, handler_dir)

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()
        if self.settings.os == "Macos":
            cmake.install()
