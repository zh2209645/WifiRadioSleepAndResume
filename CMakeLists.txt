cmake_minimum_required(VERSION 3.20)

project(WiFiSleepSwitch LANGUAGES CXX)

add_executable(WiFiSleepSwitch
    src/AppState.cpp
    src/Cli.cpp
    src/ResumeWorker.cpp
    src/ServiceActions.cpp
    src/ServiceRuntime.cpp
    src/StateSecurity.cpp
    src/WifiControl.cpp
    src/WifiQuery.cpp
    src/main.cpp
)

target_compile_features(WiFiSleepSwitch PRIVATE cxx_std_17)

target_compile_definitions(WiFiSleepSwitch PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

target_link_libraries(WiFiSleepSwitch PRIVATE
    Wlanapi
    Advapi32
    Ole32
)
