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

# executables, PROJ / GDAL data and crashpad_handler (copied by conanfile.py) go to bin.
# The generator expression avoids the per-configuration sub-folder of Visual Studio.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY $<1:${CMAKE_BINARY_DIR}/bin>)

##### VROOMGIS
include(FetchContent)
set(VROOMGIS_GIT_TAG 77b823fc6311c50956c2de949ef0351f6caf3f0c)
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
FILE(GLOB_RECURSE SRC_FILES src/*.cpp)
FILE(GLOB_RECURSE ART_FILES_C art/*.cpp)
SET(SRC_FILES ${SRC_FILES} ${ART_FILES_C})
SOURCE_GROUP(source FILES ${SRC_FILES})
FILE(GLOB_RECURSE HEAD_FILES "src/*.h")
FILE(GLOB_RECURSE ART_FILES_H art/*.h)
SET(HEAD_FILES ${HEAD_FILES} ${ART_FILES_H})
SOURCE_GROUP(header FILES ${HEAD_FILES})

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
        src/resource.rc
)

target_link_libraries(${CMAKE_PROJECT_NAME}
        vroomgis wxWidgets::wxWidgets GDAL::GDAL GEOS::geos_c CURL::libcurl sentry::sentry)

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

# upload source and debug symbols to sentry
find_program(SENTRY_CLI_NAME "sentry-cli")
message(STATUS "sentry-cli: ${SENTRY_CLI_NAME}")
if (NOT SENTRY_CLI_NAME)
    message(FATAL_ERROR "sentry-cli not found. Install sentry-cli with : pipx install sentry-cli")
else ()
    add_custom_command(TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
            COMMAND ${SENTRY_CLI_NAME}
            debug-files upload
            --auth-token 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
            --include-sources
            --org terranum
            --project fosi
            ${CMAKE_BINARY_DIR} ${CMAKE_SOURCE_DIR} ${CMAKE_BINARY_DIR}/bin
            upload-dif ${CMAKE_BINARY_DIR}/${CMAKE_PROJECT_NAME}.app)
endif ()

# create installer using CPACK
include("build/cpack_installer.cmake")
