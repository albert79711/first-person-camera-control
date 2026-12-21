cmake_minimum_required(VERSION 3.24)
project(first_person_camera_control VERSION 0.8.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(FIRST_PERSON_CAMERA_CONTROL_BUILD_TESTS "Build standalone offline unit tests" ON)

# Match VISE's static CRT on Windows so the plugin has no VC runtime DLL dependency.
if(MSVC AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(VISE_SDK_INCLUDE_DIR "" CACHE PATH
    "Path to VISE sdk/include when building outside the VISE repository")
if(VISE_SDK_INCLUDE_DIR STREQUAL "")
    get_filename_component(_vise_include "../VISE/sdk/include" ABSOLUTE)
    if(EXISTS "${_vise_include}/vise.hpp" AND EXISTS "${_vise_include}/vise.h")
        set(VISE_SDK_INCLUDE_DIR "${_vise_include}")
    endif()
endif()

if(VISE_SDK_INCLUDE_DIR STREQUAL "" OR
   NOT EXISTS "${VISE_SDK_INCLUDE_DIR}/vise.hpp" OR
   NOT EXISTS "${VISE_SDK_INCLUDE_DIR}/vise.h")
    message(FATAL_ERROR
        "VISE SDK headers (vise.h + vise.hpp) were not found. "
        "Pass -DVISE_SDK_INCLUDE_DIR=/path/to/VISE/sdk/include.")
endif()

add_library(vise_sdk_local INTERFACE)
target_include_directories(vise_sdk_local INTERFACE "${VISE_SDK_INCLUDE_DIR}")
target_compile_features(vise_sdk_local INTERFACE cxx_std_20)

find_package(Threads REQUIRED)

set(FIRST_PERSON_CAMERA_CONTROL_SOURCES
    src/logging.cpp
    src/settings.cpp
    src/memory.cpp
    src/vehicle.cpp
    src/head.cpp
    src/look.cpp
    src/fov.cpp
    src/frame.cpp
    src/follow.cpp
    src/camera.cpp
    src/menu.cpp
    src/input_guard.cpp
    src/platform.cpp
)

add_library(first_person_camera_control MODULE src/plugin.cpp ${FIRST_PERSON_CAMERA_CONTROL_SOURCES})
target_include_directories(first_person_camera_control PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include"
                                                 "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(first_person_camera_control PRIVATE vise_sdk_local Threads::Threads)
target_compile_features(first_person_camera_control PRIVATE cxx_std_20)

if(WIN32)
    set(_plugin_suffix ".asi")
else()
    set(_plugin_suffix ".so")
endif()

set_target_properties(first_person_camera_control PROPERTIES
    PREFIX ""
    OUTPUT_NAME "first-person-camera-control"
    SUFFIX "${_plugin_suffix}"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/modules"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/modules"
)

if(MSVC)
    target_compile_options(first_person_camera_control PRIVATE /W4 /WX /permissive- /utf-8)
else()
    target_compile_options(first_person_camera_control PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

if(FIRST_PERSON_CAMERA_CONTROL_BUILD_TESTS)
    include(CTest)
    add_executable(first_person_camera_control_tests
        tests/first_person_camera_control_tests.cpp ${FIRST_PERSON_CAMERA_CONTROL_SOURCES})
    target_include_directories(first_person_camera_control_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include"
                                                          "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(first_person_camera_control_tests PRIVATE vise_sdk_local Threads::Threads)
    target_compile_features(first_person_camera_control_tests PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options(first_person_camera_control_tests PRIVATE /W4 /WX /permissive- /utf-8)
    else()
        target_compile_options(first_person_camera_control_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME first_person_camera_control_unit COMMAND first_person_camera_control_tests)
endif()
