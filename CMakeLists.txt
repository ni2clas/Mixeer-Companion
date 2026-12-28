cmake_minimum_required(VERSION 3.21)

project(MixeerCompanion
    VERSION 0.1.0
    DESCRIPTION "Companion app for the Mixeer motorized fader controller"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(MIXEER_BUILD_TESTS "Build the tests" ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core SerialPort Gui Qml Quick QuickControls2)
qt_standard_project_setup(REQUIRES 6.5)
if(QT_KNOWN_POLICY_QTP0004)
    qt_policy(SET QTP0004 NEW)
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_subdirectory(src/protocol)
add_subdirectory(src/audio)
add_subdirectory(src/sync)
add_subdirectory(src/app)

if(MIXEER_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()
