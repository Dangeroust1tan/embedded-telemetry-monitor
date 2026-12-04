cmake_minimum_required(VERSION 3.22)
project(EmbeddedTelemetryMonitor VERSION 1.0.0 LANGUAGES CXX)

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

set(TELEMETRY_SANITIZER "none" CACHE STRING "Instrumentation: none, address, or thread")
set_property(CACHE TELEMETRY_SANITIZER PROPERTY STRINGS none address thread)
if(NOT TELEMETRY_SANITIZER STREQUAL "none")
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" OR NOT UNIX)
        message(FATAL_ERROR "Sanitizer presets require GCC or Clang on Linux")
    endif()
    if(TELEMETRY_SANITIZER STREQUAL "address")
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    elseif(TELEMETRY_SANITIZER STREQUAL "thread")
        add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
        add_link_options(-fsanitize=thread)
    else()
        message(FATAL_ERROR "Unknown TELEMETRY_SANITIZER setting")
    endif()
endif()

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
    src/common/time.cpp
    src/common/protocol.cpp
    src/common/client_config.cpp
    src/device/config.cpp
    src/device/faults.cpp
    src/device/fault_schedule.cpp
    src/device/sampling_worker.cpp
    src/device/sensors.cpp
    src/device/state_machine.cpp
)
target_include_directories(device_core PUBLIC include)
target_link_libraries(device_core PUBLIC Threads::Threads nlohmann_json::nlohmann_json)
enable_project_warnings(device_core)

add_executable(device_simulator src/device/main.cpp)
target_link_libraries(device_simulator PRIVATE device_core)
enable_project_warnings(device_simulator)

if(UNIX)
    add_library(networking STATIC src/networking/socket.cpp src/networking/client.cpp)
    target_include_directories(networking PUBLIC include)
    target_link_libraries(networking PUBLIC device_core)
    enable_project_warnings(networking)
    target_link_libraries(device_simulator PRIVATE networking)
    target_compile_definitions(device_simulator PRIVATE TELEMETRY_POSIX=1)
    add_executable(telemetry_monitor src/monitoring/main.cpp src/monitoring/server.cpp)
    target_link_libraries(telemetry_monitor PRIVATE networking)
    enable_project_warnings(telemetry_monitor)
endif()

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
        tests/unit/faults_test.cpp
        tests/unit/fault_schedule_test.cpp
        tests/unit/sensors_test.cpp
        tests/unit/sampling_worker_test.cpp
        tests/unit/state_machine_test.cpp
    )
    target_link_libraries(device_unit_tests PRIVATE device_core GTest::gtest_main)
    if(UNIX)
        target_sources(device_unit_tests PRIVATE tests/unit/networking_test.cpp)
        target_link_libraries(device_unit_tests PRIVATE networking)
    endif()
    enable_project_warnings(device_unit_tests)
    include(GoogleTest)
    gtest_discover_tests(device_unit_tests PROPERTIES TIMEOUT 20 DISCOVERY_MODE PRE_TEST)
    add_test(NAME SimulatorSmoke
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/simulator_smoke.py"
                "$<TARGET_FILE:device_simulator>" "${CMAKE_CURRENT_SOURCE_DIR}/config/device.json")
    set_tests_properties(SimulatorSmoke PROPERTIES TIMEOUT 30)
    add_test(NAME FaultAcceptance
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/fault_acceptance.py"
                "$<TARGET_FILE:device_simulator>" "${CMAKE_CURRENT_SOURCE_DIR}")
    set_tests_properties(FaultAcceptance PROPERTIES TIMEOUT 30)
    if(UNIX)
        execute_process(COMMAND "${Python3_EXECUTABLE}" -c "import pytest, plotly"
                        RESULT_VARIABLE PYTHON_TEST_DEPENDENCIES)
        if(NOT PYTHON_TEST_DEPENDENCIES EQUAL 0)
            message(FATAL_ERROR "Install requirements.txt in a venv and configure with -DPython3_EXECUTABLE=/path/to/venv/bin/python")
        endif()
        add_test(NAME NetworkAcceptance
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/network_acceptance.py"
                    "$<TARGET_FILE:device_simulator>" "$<TARGET_FILE:telemetry_monitor>"
                    "${CMAKE_CURRENT_SOURCE_DIR}")
        set_tests_properties(NetworkAcceptance PROPERTIES TIMEOUT 45)
        add_test(NAME PythonIntegration
            COMMAND "${Python3_EXECUTABLE}" -m pytest "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration"
                    --build-dir "${CMAKE_CURRENT_BINARY_DIR}"
                    --artifacts-dir "${CMAKE_CURRENT_BINARY_DIR}/integration-artifacts" -q)
        set_tests_properties(PythonIntegration PROPERTIES TIMEOUT 240)
    endif()
endif()
