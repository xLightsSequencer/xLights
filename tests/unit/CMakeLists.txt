# Unit tests for src-core (Catch2).
#
# Standalone project -- it does not need wxWidgets, the dependency bundle, or the
# main xLights build, so it works the same on macOS, Linux and Windows:
#
#   cmake -S tests/unit -B build-tests -G Xcode      # macOS: open build-tests/xLights-unit-tests.xcodeproj
#   cmake -S tests/unit -B build-tests -G Ninja      # or Ninja / Make / VS
#   cmake --build build-tests && ctest --test-dir build-tests --output-on-failure
#
# It is also reachable from the root build with -DXL_BUILD_TESTS=ON.
#
# Layout: src-core sources go into the xlights_core_testlib static library via
# core_sources.cmake; each tests/unit/test_*.cpp is globbed into the one test
# executable. Growing coverage = add a source to core_sources.cmake (once the
# test needs it) and drop a test_*.cpp next to this file.
cmake_minimum_required(VERSION 3.20)
project(xLights-unit-tests CXX C)

set(XL_REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." CACHE INTERNAL "")
get_filename_component(XL_REPO_ROOT "${XL_REPO_ROOT}" ABSOLUTE)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

include(CTest)

# The same submodule the Xcode target builds, so every platform tests with one version.
if(NOT EXISTS "${XL_REPO_ROOT}/dependencies/Catch2/CMakeLists.txt")
    message(FATAL_ERROR "dependencies/Catch2 is empty: run git submodule update --init dependencies/Catch2")
endif()
add_subdirectory(${XL_REPO_ROOT}/dependencies/Catch2 catch2-build)
list(APPEND CMAKE_MODULE_PATH ${XL_REPO_ROOT}/dependencies/Catch2/extras)
# Under the root build, wx's directory-wide _UNICODE makes Catch2 define wmain,
# which a /subsystem:console exe doesn't link against.
if(WIN32)
    target_compile_definitions(Catch2WithMain PRIVATE DO_NOT_USE_WMAIN)
endif()

# Two ways to get src-core under test:
#   lean (default)  - the handful of leaf files in core_sources.cmake; no third-party
#                     libraries needed. Runs everywhere.
#   full core       - the real src-core as the static library xlights_core (the same
#                     source list the root build uses), plus the tests in core/.
#                     Needs the third-party dev packages (see XLightsCoreLib.cmake).
option(XL_TEST_FULL_CORE "Link the tests against the whole of src-core (needs third-party libs)" OFF)

if(XL_TEST_FULL_CORE)
    include(${CMAKE_CURRENT_LIST_DIR}/XLightsCoreLib.cmake)
    add_library(xlights_core_testlib INTERFACE)
    target_link_libraries(xlights_core_testlib INTERFACE xlights_core)
else()
    include(${CMAKE_CURRENT_LIST_DIR}/core_sources.cmake)
    add_library(xlights_core_testlib STATIC ${XL_TEST_CORE_SOURCES})
    target_include_directories(xlights_core_testlib PUBLIC
        ${XL_REPO_ROOT}/src-core
        ${XL_REPO_ROOT}/src-core/utils
        ${CMAKE_CURRENT_LIST_DIR}                        # support/TempDir.h
        ${XL_REPO_ROOT}/include                          # log.h
        ${XL_REPO_ROOT}/dependencies/spdlog/include
        ${XL_REPO_ROOT}/dependencies/pugixml/src)
    if(MSVC)
        target_compile_options(xlights_core_testlib PUBLIC /utf-8)
    endif()
endif()

file(GLOB XL_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/test_*.cpp)
if(XL_TEST_FULL_CORE)
    file(GLOB XL_TEST_CORE_ONLY CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/core/test_*.cpp)
    list(APPEND XL_TEST_SOURCES ${XL_TEST_CORE_ONLY})
endif()
add_executable(xlights_unit_tests ${XL_TEST_SOURCES})
target_link_libraries(xlights_unit_tests PRIVATE xlights_core_testlib Catch2::Catch2WithMain)
if(XL_TEST_FULL_CORE AND NOT APPLE)
    target_sources(xlights_unit_tests PRIVATE ${CMAKE_CURRENT_LIST_DIR}/support/GLFunctionPointers.cpp)
endif()
# The bundle's DLLs (bin64) next to the exe; catch_discover_tests runs it as part of the build.
if(XL_TEST_FULL_CORE AND WIN32)
    add_custom_command(TARGET xlights_unit_tests PRE_LINK
        COMMAND ${CMAKE_COMMAND}
            "-DSRC_DIR=${XL_REPO_ROOT}/bin64"
            "-DDST_DIR=$<TARGET_FILE_DIR:xlights_unit_tests>"
            "-DGLOB_PAT=*.dll"
            -P "${XL_REPO_ROOT}/cmake/safe_copy_dlls.cmake")
endif()

# Release builds use -ffast-math; the NaN/inf guards only mean something when
# the test is compiled the same way.
if(NOT MSVC)
    set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/test_float_checks.cpp
        PROPERTIES COMPILE_OPTIONS "-ffast-math;-O2;-Wno-unknown-warning-option;-Wno-nan-infinity-disabled")
endif()

include(Catch)
# ctest runs each test case in its own process, in parallel. The PixLite tests (core/, not
# built on Windows) all need the fixed UDP discovery port 49150, so they take a lock and run
# one at a time. The [loopback_udp] tests send datagrams to a Discovery port on loopback;
# Discovery binds with SO_REUSEADDR, so two of them on the same port steal each other's
# replies. They pick their port from the kernel, and the lock keeps them from overlapping.
set(XL_NOT_LOCKED "")
# SDL's ALSA driver has a thread that looks for new sound cards, and each process waits up
# to 0.1 s for it on exit. The dummy driver has no such thread.
set(XL_TEST_ENV "")
if(XL_TEST_FULL_CORE AND NOT WIN32 AND NOT APPLE)
    set(XL_TEST_ENV ENVIRONMENT_MODIFICATION "SDL_AUDIODRIVER=set:dummy")
endif()
if(XL_TEST_FULL_CORE AND NOT WIN32)
    catch_discover_tests(xlights_unit_tests TEST_SPEC "[pixlite3]" TEST_LIST xlights_unit_tests_PIXLITE
        PROPERTIES RESOURCE_LOCK pixlite_udp_port ${XL_TEST_ENV})
    catch_discover_tests(xlights_unit_tests TEST_SPEC "[loopback_udp]" TEST_LIST xlights_unit_tests_LOOPBACK_UDP
        PROPERTIES RESOURCE_LOCK loopback_udp_port ${XL_TEST_ENV})
    set(XL_NOT_LOCKED "~[pixlite3]~[loopback_udp]")
endif()
if(XL_TEST_VULKAN)
    catch_discover_tests(xlights_unit_tests TEST_SPEC "~[gpu]${XL_NOT_LOCKED}"
        PROPERTIES ${XL_TEST_ENV})
    # A software Vulkan device (lavapipe on CI) only takes compute work with
    # XL_VULKAN_ALLOW_CPU set. Only these tests get it: the rest keep their CPU paths.
    catch_discover_tests(xlights_unit_tests TEST_SPEC "[gpu]" TEST_LIST xlights_unit_tests_GPU
        PROPERTIES ENVIRONMENT "XL_VULKAN_ALLOW_CPU=1" ${XL_TEST_ENV})
elseif(XL_NOT_LOCKED)
    catch_discover_tests(xlights_unit_tests TEST_SPEC "${XL_NOT_LOCKED}"
        PROPERTIES ${XL_TEST_ENV})
else()
    catch_discover_tests(xlights_unit_tests)
endif()
