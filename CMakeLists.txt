cmake_minimum_required(VERSION 3.16)

set(NOI_VERSION "" CACHE STRING "Override project version (default: derived from git tag)")
if(NOT NOI_VERSION)
    find_package(Git QUIET)
    if(Git_FOUND)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" describe --tags --abbrev=0 --match "v[0-9]*.[0-9]*.[0-9]*"
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            OUTPUT_VARIABLE _noi_git_tag
            RESULT_VARIABLE _noi_git_rc
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
        if(_noi_git_rc EQUAL 0 AND _noi_git_tag MATCHES "^v([0-9]+\\.[0-9]+\\.[0-9]+)")
            set(NOI_VERSION "${CMAKE_MATCH_1}")
        endif()
    endif()
endif()
if(NOT NOI_VERSION)
    set(NOI_VERSION "0.0.0")
endif()

project(noi VERSION ${NOI_VERSION} LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_library(noi INTERFACE)
target_include_directories(noi INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

add_executable(noi_cli src/noi_cli.c)
set_target_properties(noi_cli PROPERTIES OUTPUT_NAME noi)
target_link_libraries(noi_cli PRIVATE noi)
if(MSVC)
    target_compile_definitions(noi_cli PRIVATE _CRT_SECURE_NO_WARNINGS)
elseif(UNIX)
    target_compile_options(noi_cli PRIVATE -Wall -Wextra -Werror)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(test_noi tests/test_noi.c)
    target_link_libraries(test_noi PRIVATE noi)
    if(MSVC)
        target_compile_definitions(test_noi PRIVATE _CRT_SECURE_NO_WARNINGS)
    elseif(UNIX)
        target_compile_options(test_noi PRIVATE -Wall -Wextra -Werror)
    endif()
    add_test(NAME test_noi COMMAND test_noi)
endif()
