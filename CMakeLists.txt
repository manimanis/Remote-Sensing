cmake_minimum_required(VERSION 3.20)
project(RemoteSensing VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(RMT_BUILD_QT "Build Qt 6 desktop GUI application" ON)
option(RMT_BUILD_TESTS "Build GoogleTest unit and integration tests" ON)
option(RMT_BUILD_EXAMPLES "Build examples and sample dataset generator" ON)
option(RMT_ENABLE_LIBTIFF "Enable GeoTIFF support via libtiff" ON)

# ---------------------------------------------------------------------------
# 1. Core independent image processing library (no GUI dependency)
# ---------------------------------------------------------------------------
add_library(rmtsensing_core STATIC
    core/src/satellite_data.cpp
    core/src/filters.cpp
    core/src/spectral_indices.cpp
    core/src/io.cpp
    core/src/pipeline.cpp
)

target_include_directories(rmtsensing_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/core/include
)

if(RMT_ENABLE_LIBTIFF)
    find_package(TIFF QUIET)
    if(TIFF_FOUND)
        target_compile_definitions(rmtsensing_core PUBLIC RMT_HAS_LIBTIFF)
        target_link_libraries(rmtsensing_core PUBLIC TIFF::TIFF)
        message(STATUS "GeoTIFF support enabled (libtiff found)")
    else()
        message(WARNING "libtiff not found: building without GeoTIFF support")
    endif()
endif()

if(MSVC)
    target_compile_options(rmtsensing_core PRIVATE /W4 /utf-8)
else()
    target_compile_options(rmtsensing_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# 2. CLI batch processor
# ---------------------------------------------------------------------------
add_executable(rmtsensing_cli cli/rmtsensing_cli.cpp)
target_link_libraries(rmtsensing_cli PRIVATE rmtsensing_core)

# ---------------------------------------------------------------------------
# 3. Qt 6 desktop application (replaces legacy C++ MFC UI)
# ---------------------------------------------------------------------------
if(RMT_BUILD_QT)
    find_package(Qt6 COMPONENTS Widgets QUIET)
    if(Qt6_FOUND)
        set(CMAKE_AUTOMOC ON)
        add_executable(rmtsensing_qt
            app/qt/main.cpp
            app/qt/MainWindow.cpp
            app/qt/MainWindow.hpp
            app/qt/HistogramWidget.cpp
            app/qt/HistogramWidget.hpp
            app/qt/ImageViewerWidget.cpp
            app/qt/ImageViewerWidget.hpp
        )
        target_link_libraries(rmtsensing_qt PRIVATE rmtsensing_core Qt6::Widgets)
        message(STATUS "Qt 6 GUI enabled")
    else()
        message(STATUS "Qt6::Widgets not found: skipping rmtsensing_qt target")
    endif()
endif()

# ---------------------------------------------------------------------------
# 4. Examples / sample dataset generator
# ---------------------------------------------------------------------------
if(RMT_BUILD_EXAMPLES)
    add_executable(generate_samples examples/generate_samples.cpp)
    target_link_libraries(generate_samples PRIVATE rmtsensing_core)
endif()

# ---------------------------------------------------------------------------
# 5. GoogleTest unit & integration tests
# ---------------------------------------------------------------------------
if(RMT_BUILD_TESTS)
    enable_testing()
    find_package(GTest QUIET)
    if(NOT GTest_FOUND)
        include(FetchContent)
        FetchContent_Declare(
            googletest
            URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
        )
        set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
        FetchContent_MakeAvailable(googletest)
    endif()

    add_executable(rmtsensing_tests
        tests/test_satellite_data.cpp
        tests/test_filters.cpp
        tests/test_spectral_indices.cpp
        tests/test_pipeline_integration.cpp
    )
    target_link_libraries(rmtsensing_tests PRIVATE rmtsensing_core GTest::gtest_main)
    include(GoogleTest)
    gtest_discover_tests(rmtsensing_tests)
endif()
