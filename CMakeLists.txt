cmake_minimum_required(VERSION 3.22)
project(EmbeddedTelemetryMonitor VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

include(CTest)
include(FetchContent)
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

FetchContent_Declare(nlohmann_json
    URL https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.11.3
    URL_HASH SHA256=0d8ef5af7f9794e3263480193c491549b2ba6cc74bb018906202ada498a79406
)
set(JSON_Install OFF CACHE BOOL "Skip installing the JSON dependency")
FetchContent_MakeAvailable(nlohmann_json)

function(enable_project_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

add_library(device_core STATIC
    src/common/json_log.cpp
    src/device/config.cpp
    src/device/sampling_worker.cpp
    src/device/sensors.cpp
    src/device/state_machine.cpp
)
target_include_directories(device_core PUBLIC include)
target_link_libraries(device_core PUBLIC Threads::Threads PRIVATE nlohmann_json::nlohmann_json)
enable_project_warnings(device_core)

add_executable(device_simulator src/device/main.cpp)
target_link_libraries(device_simulator PRIVATE device_core)
enable_project_warnings(device_simulator)

if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    FetchContent_Declare(googletest
        URL https://codeload.github.com/google/googletest/tar.gz/refs/tags/v1.15.2
        URL_HASH SHA256=7b42b4d6ed48810c5362c265a17faebe90dc2373c885e5216439d37927f02926
    )
    if(MSVC)
        set(gtest_force_shared_crt ON CACHE BOOL "Use the same CRT as device_core")
    endif()
    set(BUILD_GMOCK OFF CACHE BOOL "Skip unused GoogleMock targets")
    set(INSTALL_GTEST OFF CACHE BOOL "Skip installing GoogleTest")
    FetchContent_MakeAvailable(googletest)

    add_executable(device_unit_tests
        tests/unit/bounded_queue_test.cpp
        tests/unit/config_test.cpp
        tests/unit/sensors_test.cpp
        tests/unit/sampling_worker_test.cpp
        tests/unit/state_machine_test.cpp
    )
    target_link_libraries(device_unit_tests PRIVATE device_core GTest::gtest_main)
    enable_project_warnings(device_unit_tests)
    include(GoogleTest)
    gtest_discover_tests(device_unit_tests PROPERTIES TIMEOUT 10)
    add_test(NAME SimulatorSmoke
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/simulator_smoke.py"
                "$<TARGET_FILE:device_simulator>" "${CMAKE_CURRENT_SOURCE_DIR}/config/device.json")
    set_tests_properties(SimulatorSmoke PROPERTIES TIMEOUT 30)
endif()
