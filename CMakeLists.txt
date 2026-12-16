cmake_minimum_required(VERSION 3.16)
project(noi VERSION 1.0.0 LANGUAGES C)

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
