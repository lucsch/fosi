# CMAKE BUILD FILE FOR FOSI
cmake_minimum_required(VERSION 3.20) # FetchContent_MakeAvailable, required by vroomgis

PROJECT("Fosi")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/build ${CMAKE_MODULE_PATH})

# using git version
set(${PROJECT_NAME}_MAJOR_VERSION "1")
set(${PROJECT_NAME}_MINOR_VERSION "0")
include(version)

# defining cmake version for installer mainly
set(CMAKE_PROJECT_VERSION_MAJOR ${${PROJECT_NAME}_MAJOR_VERSION})
set(CMAKE_PROJECT_VERSION_MINOR ${${PROJECT_NAME}_MINOR_VERSION})
set(CMAKE_PROJECT_VERSION_PATCH ${GIT_NUMBER})
include_directories(${CMAKE_CURRENT_BINARY_DIR})

# Dependencies are provided by Conan 2 (CMakeToolchain + CMakeDeps), see README.md
find_package(wxWidgets CONFIG REQUIRED)
find_package(GDAL CONFIG REQUIRED)
find_package(geos CONFIG REQUIRED)
find_package(CURL CONFIG REQUIRED)
find_package(sentry CONFIG REQUIRED)
# OpenMP: parallel SLBL loop (src/core/demutilfns.cpp). Runtime from Conan with apple-clang (llvm-openmp,
# static), from the compiler elsewhere (libgomp, vcomp). Without it the loop runs sequentially.
find_package(OpenMP)
if (TARGET OpenMP::OpenMP_CXX)
    message(STATUS "OpenMP: parallel SLBL enabled")
else ()
    message(WARNING "OpenMP not found: the SLBL computation runs on a single core")
endif ()

# executables, PROJ / GDAL data and crashpad_handler (copied by conanfile.py) go to bin.
# The generator expression avoids the per-configuration sub-folder of Visual Studio.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY $<1:${CMAKE_BINARY_DIR}/bin>)

##### VROOMGIS
include(FetchContent)
set(VROOMGIS_GIT_TAG 774c3bd063053752a8d97097c839f1ec63685bd0)
FetchContent_Declare(
        vroomgis
        GIT_REPOSITORY https://github.com/terranum-ch/vroomgis.git
        GIT_TAG ${VROOMGIS_GIT_TAG})
message(STATUS "getting vroomgis commit ${VROOMGIS_GIT_TAG}")
set(BUILD_TESTS OFF CACHE INTERNAL "Turn off vroomgis tests")
set(BUILD_APPS OFF CACHE INTERNAL "Turn off vroomgis apps")
set(BUILD_VROOMGIS_WITH_CONAN ON CACHE INTERNAL "vroomgis uses the Conan packages")
FetchContent_MakeAvailable(vroomgis)

# Export for sourcetrail
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# disable CRT warnings on Windows
if (MSVC)
    add_definitions(-D_CRT_SECURE_NO_WARNINGS)
endif ()

# SOURCES FILES
set(SRC_FILES
        src/accelerators.cpp
        src/app.cpp
        src/createslbl_dlg.cpp
        src/Excel.cpp
        src/frameabout.cpp
        src/framemain.cpp
        src/plint_dlg.cpp
        src/plintoperation.cpp
        src/plinttool.cpp
        src/plintvieweroverlay.cpp
        src/preference_dlg.cpp
        src/profile_dlg.cpp
        src/profileoperation.cpp
        src/profileview_dlg.cpp
        src/telemetry.cpp
        src/toolbarbitmaps.cpp
        src/update.cpp
        src/core/demutilfns.cpp
        src/core/demutilopts.cpp
        src/core/wildmagic.cpp
)
source_group(source FILES ${SRC_FILES})

set(HEAD_FILES
        src/accelerators.h
        src/app.h
        src/createslbl_dlg.h
        src/Excel.h
        src/frameabout.h
        src/framemain.h
        src/log.h
        src/plint_dlg.h
        src/plintoperation.h
        src/plinttool.h
        src/plintvieweroverlay.h
        src/preference_dlg.h
        src/profile_dlg.h
        src/profileoperation.h
        src/profileview_dlg.h
        src/telemetry.h
        src/toolbarbitmaps.h
        src/update.h
        src/core/demutil.h
        src/core/demutilopts.h
)
source_group(header FILES ${HEAD_FILES})

#INCLUDE
INCLUDE_DIRECTORIES("${PROJECT_SOURCE_DIR}/src/")
INCLUDE_DIRECTORIES("${PROJECT_SOURCE_DIR}/art/")

# OSX Stuff
set(MACOSX_BUNDLE_ICON_FILE art/fosi.icns)
set(ICON_PATH "${CMAKE_SOURCE_DIR}/art/fosi.icns")
set_source_files_properties(${ICON_PATH} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

# Executable
ADD_EXECUTABLE(${CMAKE_PROJECT_NAME}
        MACOSX_BUNDLE WIN32
        ${ICON_PATH}
        ${SRC_FILES}
        ${HEAD_FILES}
        src/resource.rc
)

target_link_libraries(${CMAKE_PROJECT_NAME}
        vroomgis wxWidgets::wxWidgets GDAL::GDAL GEOS::geos_c CURL::libcurl sentry::sentry)
if (TARGET OpenMP::OpenMP_CXX)
    target_link_libraries(${CMAKE_PROJECT_NAME} OpenMP::OpenMP_CXX)
endif ()

# Copy plist to ToolMap (should be after add executable!
configure_file(build/custominfo.plist ${CMAKE_BINARY_DIR}/custominfo.plist)
set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES MACOSX_BUNDLE_INFO_PLIST ${CMAKE_BINARY_DIR}/custominfo.plist)

# adding multi-core support for Visual Studio Compiler
IF (MSVC)
    SET(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /MP")
    MESSAGE(STATUS "Adding multiprocessor support for Visual Studio (/MP Flag)")
ENDIF (MSVC)

# Install step for copying *dylib into application bundle on OSX and for changing their reference from
# absolute to relative
IF (APPLE)
    # change cmake_install_prefix from /usr/local to the binary directory
    set(CMAKE_INSTALL_PREFIX ${CMAKE_BINARY_DIR})
    set(APPS ${CMAKE_INSTALL_PREFIX}/bin/${CMAKE_PROJECT_NAME}.app)  # paths to executables
    set(DIRS ${CMAKE_INSTALL_PREFIX}/bin/)  # paths to executables
    INSTALL(CODE "
   include(BundleUtilities)
   fixup_bundle(\"${APPS}\"   \"\"   \"${DIRS}\")
   " COMPONENT Runtime)
ENDIF (APPLE)

# generate dsym files on OSX
# dsym files will be moved out of binary in install part (see cpack_installer.cmake)
if (APPLE)
    find_program(DSYMUTIL_PROGRAM dsymutil)
    if (DSYMUTIL_PROGRAM)
        foreach (lang C CXX)
            foreach (var LINK_EXECUTABLE CREATE_SHARED_LIBRARY)
                set(CMAKE_${lang}_${var} "${CMAKE_${lang}_${var}}" "${DSYMUTIL_PROGRAM} <TARGET>")
            endforeach ()
        endforeach ()
    endif ()
endif ()

# upload source and debug symbols to sentry with Sentry CLI v4 (command "sentry").
# Authentication: "sentry auth login" on a workstation, SENTRY_AUTH_TOKEN in CI.
# The debug files are searched in bin (executable, .app with its dSYM, .pdb, crashpad_handler).
find_program(SENTRY_CLI_NAME sentry)
message(STATUS "Sentry CLI: ${SENTRY_CLI_NAME}")
if (NOT SENTRY_CLI_NAME)
    message(FATAL_ERROR "Sentry CLI not found. Install it with: pipx install sentry-cli (provides the 'sentry' command)")
else ()
    add_custom_command(TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E env SENTRY_ORG=terranum SENTRY_PROJECT=fosi
            ${SENTRY_CLI_NAME} debug-files upload --include-sources --no-wait ${CMAKE_BINARY_DIR}/bin
            VERBATIM)
endif ()

# unit tests (GoogleTest, provided by Conan), run with ctest
option(FOSI_BUILD_TESTS "Build the unit tests" ON)
if (FOSI_BUILD_TESTS)
    enable_testing()
    add_subdirectory(test)
endif ()

# create installer using CPACK
include("build/cpack_installer.cmake")
