cmake_minimum_required(VERSION 3.25)

project(highraven VERSION 1.23.0 LANGUAGES CXX)
# In the programs' version on Windows and in the packages.
set(HIGHRAVEN_VENDOR "Rangel Reale")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(APPLE)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 20)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
endif()

# Every program can be loaded anywhere, also the hook, which has no Qt to ask for it. The others do
# that by themselves.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include(CheckPIESupported)
    check_pie_supported(LANGUAGES CXX)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

# Every program goes to one folder: the hook, Watcher and the UI look for each other beside
# themselves.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)
include(HighRavenCcache)
include(HighRavenQt)
include(HighRavenEcAppLog)
include(HighRavenShared)
include(HighRavenTargets)
include(HighRavenDashboard) # with the options of HighRavenTargets
include(HighRavenPrecompiled)

enable_testing()

add_subdirectory(src)
add_subdirectory(apps)
add_subdirectory(tests)
add_subdirectory(tools/icons)

if(HIGHRAVEN_PRECOMPILE)
    highraven_precompile_headers()
endif()

include(HighRavenPackage)
