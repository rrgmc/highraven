# ECAppLog C++ client (https://github.com/RangelReale/ecapplog-cpp), fetched as a static library.
# Excluded from ALL and from install so its headers and static archives do not enter our packages.

include(FetchContent)

function(highraven_fetch_ecapplog)
    # ecapplog-cpp uses no Qt, so skip AUTOMOC/AUTOUIC inside its directory scope.
    # Keep the parent's C++20 standard: mixing C++17 and C++20 across ecapplogcpp/Data.h's
    # `inline static const std::string` triggers a SIGBUS at startup under Apple libc++.
    set(CMAKE_AUTOMOC OFF)
    set(CMAKE_AUTOUIC OFF)
    # nlohmann_json 3.10.5 (fetched by ecapplog-cpp) declares cmake_minimum_required(VERSION 3.1),
    # which CMake 4.x refuses unless a policy floor is given.
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
    # Silence CMP0135 dev warnings for URL archives declared inside ecapplog-cpp.
    set(CMAKE_POLICY_DEFAULT_CMP0135 NEW)

    set(ECAPPLOGCPP_BUILD_STATIC ON CACHE BOOL "" FORCE)
    set(ECAPPLOGCPP_BUILD_SHARED OFF CACHE BOOL "" FORCE)
    set(ECAPPLOGCPP_BUILD_SAMPLES OFF CACHE BOOL "" FORCE)
    set(ECAPPLOGCPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(SOCKPP_BUILD_STATIC ON CACHE BOOL "" FORCE)
    set(SOCKPP_BUILD_SHARED OFF CACHE BOOL "" FORCE)
    set(JSON_Install OFF CACHE BOOL "" FORCE)
    set(JSON_BuildTests OFF CACHE BOOL "" FORCE)

    set(extra_args)
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.28)
        list(APPEND extra_args EXCLUDE_FROM_ALL)
    endif()

    FetchContent_Declare(
        ecapplogcpp
        URL https://github.com/RangelReale/ecapplog-cpp/archive/7b6936c15686077e712d78401b10b8a914c2a199.zip
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        PATCH_COMMAND ${CMAKE_COMMAND} -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/PatchEcAppLog.cmake"
        ${extra_args}
    )

    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.28)
        FetchContent_MakeAvailable(ecapplogcpp)
    else()
        FetchContent_GetProperties(ecapplogcpp)
        if(NOT ecapplogcpp_POPULATED)
            FetchContent_Populate(ecapplogcpp)
            add_subdirectory("${ecapplogcpp_SOURCE_DIR}" "${ecapplogcpp_BINARY_DIR}" EXCLUDE_FROM_ALL)
        endif()
    endif()
endfunction()

highraven_fetch_ecapplog()

# Treat third-party headers as system headers so High Raven's warnings-as-errors never trips on them.
get_target_property(highraven_ecapplog_includes ecapplogcpp-static INTERFACE_INCLUDE_DIRECTORIES)
if(highraven_ecapplog_includes)
    set_target_properties(ecapplogcpp-static PROPERTIES
        INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${highraven_ecapplog_includes}")
endif()

# ecapplog-cpp and sockpp link `-lc -lstdc++` for all UNIX platforms; macOS uses libc++.
if(APPLE)
    foreach(target ecapplogcpp-static sockpp-static)
        foreach(prop LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
            get_target_property(libs ${target} ${prop})
            if(libs)
                list(REMOVE_ITEM libs c stdc++)
                set_target_properties(${target} PROPERTIES ${prop} "${libs}")
            endif()
        endforeach()
    endforeach()
endif()
