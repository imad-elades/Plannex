cmake_minimum_required(VERSION 3.16)
project(planc VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Export compile commands for tooling
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Compiler flags
if(MSVC)
    add_compile_options(/W4 /utf-8 /D_CRT_SECURE_NO_WARNINGS)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

# Vendored cJSON (MIT)
add_library(cjson STATIC third_party/cJSON.c)
target_include_directories(cjson PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
if(MSVC)
    target_compile_options(cjson PRIVATE /w)
else()
    target_compile_options(cjson PRIVATE -w)
endif()

# Core engine library (libplanc)
set(PLANC_SOURCES
    src/rng.c
    src/json_io.c
    src/validate.c
    src/tt_solver.c
    src/exam_solver.c
    src/verify.c
)

add_library(planc_lib STATIC ${PLANC_SOURCES})
set_target_properties(planc_lib PROPERTIES OUTPUT_NAME libplanc)
target_include_directories(planc_lib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(planc_lib PUBLIC cjson)
if(NOT WIN32)
    target_link_libraries(planc_lib PUBLIC m)
endif()

# CLI / JSON-RPC executable (planc)
add_executable(planc_cli src/main.c)
set_target_properties(planc_cli PROPERTIES OUTPUT_NAME planc)
target_link_libraries(planc_cli PRIVATE planc_lib)

# Unit tests executable
enable_testing()
add_executable(planc_tests tests/test_engine.c)
target_link_libraries(planc_tests PRIVATE planc_lib)
add_test(NAME planc_unit_tests COMMAND planc_tests)
