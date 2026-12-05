# ReImagined: unit tests for the F0-3 extension plumbing (save extension chunk,
# id ranges, registries). Standalone on purpose: it compiles only the
# self-contained parts of uplink/src/reimagined/core, without SDL/OpenGL or the game.
#
#   cmake -S tests/reimagined -B build/tests-reimagined
#   cmake --build build/tests-reimagined
#   ctest --test-dir build/tests-reimagined --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(UplinkReImaginedTests CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(RI_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/src")

add_executable(ri_core_tests
    test_core.cpp
    ${RI_SRC}/reimagined/core/ids.cpp
    ${RI_SRC}/reimagined/core/registrar.cpp
    ${RI_SRC}/reimagined/core/saveext.cpp
    ${RI_SRC}/reimagined/core/objectregistry.cpp
    ${RI_SRC}/reimagined/core/toolregistry.cpp
    ${RI_SRC}/reimagined/core/screenregistry.cpp
)
target_include_directories(ri_core_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_core_tests PRIVATE /W4)
else()
    target_compile_options(ri_core_tests PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_test(NAME ri_core_tests COMMAND ri_core_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
