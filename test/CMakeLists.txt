# Unit tests of FOSI (GoogleTest). Only the code without user interface is tested: its
# sources are compiled again here, the application itself is not linked.
find_package(GTest CONFIG REQUIRED)

add_executable(FosiTests
        test_main.cpp
        test_demfit.cpp
        test_excel.cpp
        test_plintoperation.cpp
        test_profileoperation.cpp
        ${PROJECT_SOURCE_DIR}/src/Excel.cpp
        ${PROJECT_SOURCE_DIR}/src/plintoperation.cpp
        ${PROJECT_SOURCE_DIR}/src/profileoperation.cpp
        ${PROJECT_SOURCE_DIR}/src/core/demutilfns.cpp
        ${PROJECT_SOURCE_DIR}/src/core/wildmagic.cpp
)
target_include_directories(FosiTests PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(FosiTests PRIVATE vroomgis wxWidgets::wxWidgets GDAL::GDAL GTest::gtest)
if (TARGET OpenMP::OpenMP_CXX)
    target_link_libraries(FosiTests PRIVATE OpenMP::OpenMP_CXX)
endif ()

# Outside of bin: bin is packaged and its debug files are uploaded to Sentry.
# The generator expression avoids the per-configuration sub-folder of Visual Studio.
set_target_properties(FosiTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY $<1:${CMAKE_BINARY_DIR}/test>)

include(GoogleTest)
gtest_discover_tests(FosiTests DISCOVERY_MODE PRE_TEST)
