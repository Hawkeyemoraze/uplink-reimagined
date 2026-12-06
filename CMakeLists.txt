# =============================================================================
#  Uplink ReImagined - modern build
#
#  Replaces the Visual Studio 2005 solution (uplink/src/Uplink.sln) and the
#  Linux makefiles. Primary target: Windows 11, x64, Visual Studio 2022/2026,
#  dependencies from vcpkg (see vcpkg.json). Linux builds use system packages.
#
#  The original .vcproj/.sln/makefiles are kept untouched for reference only.
# =============================================================================
cmake_minimum_required(VERSION 3.25)

project(UplinkReImagined
    VERSION 10.0.0
    DESCRIPTION "Uplink (Dev CD source) modernization"
    LANGUAGES C CXX)

# ---- options ----------------------------------------------------------------
set(UPLINK_EDITION "FULLGAME" CACHE STRING "Game edition: FULLGAME, DEMOGAME or TESTGAME")
set_property(CACHE UPLINK_EDITION PROPERTY STRINGS FULLGAME DEMOGAME TESTGAME)
option(UPLINK_CHEATS        "Enable the F1 cheat screen (CHEATMODES_ENABLED)" OFF)
option(UPLINK_STAGE_DATA    "Copy the .dat game data next to the built exe" ON)
set(UPLINK_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/uplink/bin" CACHE PATH
    "Folder holding data.dat, graphics.dat, ... (Dev CD copy or your installed Uplink)")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 99)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# ---- dependencies ------------------------------------------------------------
find_package(OpenGL REQUIRED)
find_package(SDL2 CONFIG REQUIRED)
find_package(SDL2_mixer CONFIG QUIET)
find_package(Freetype REQUIRED)
find_package(TIFF REQUIRED)
find_package(ZLIB REQUIRED)            # ReImagined: D2-a mod archives (bungle)

# SDL2_mixer: vcpkg/CMake config first, pkg-config fallback (older distros).
if(TARGET SDL2_mixer::SDL2_mixer)
    set(UPLINK_SDL_MIXER SDL2_mixer::SDL2_mixer)
elseif(TARGET SDL2_mixer::SDL2_mixer-static)
    set(UPLINK_SDL_MIXER SDL2_mixer::SDL2_mixer-static)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL2MIXER REQUIRED IMPORTED_TARGET SDL2_mixer)
    set(UPLINK_SDL_MIXER PkgConfig::SDL2MIXER)
endif()

# FTGL: vcpkg ships a CMake config; distros ship pkg-config.
find_package(FTGL CONFIG QUIET)
if(TARGET FTGL::FTGL)
    set(UPLINK_FTGL FTGL::FTGL)
elseif(TARGET ftgl)            # vcpkg's FTGL export has no namespace
    set(UPLINK_FTGL ftgl)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(FTGLPC REQUIRED IMPORTED_TARGET ftgl)
    set(UPLINK_FTGL PkgConfig::FTGLPC)
endif()

# libmikmod renders the original .uni soundtrack (see soundgarden_sdlmixer.cpp).
option(UPLINK_WITH_MIKMOD "Play the original MikMod .uni music via libmikmod" ON)
if(UPLINK_WITH_MIKMOD)
    find_path(MIKMOD_INCLUDE_DIR mikmod.h REQUIRED)
    find_library(MIKMOD_LIBRARY NAMES mikmod mikmod-static libmikmod REQUIRED)
    add_library(uplink_mikmod INTERFACE)
    target_include_directories(uplink_mikmod INTERFACE ${MIKMOD_INCLUDE_DIR})
    target_link_libraries(uplink_mikmod INTERFACE ${MIKMOD_LIBRARY})
    target_compile_definitions(uplink_mikmod INTERFACE SG_HAVE_MIKMOD)
    if(MIKMOD_LIBRARY MATCHES "mikmod-static")
        target_compile_definitions(uplink_mikmod INTERFACE MIKMOD_STATIC)
    endif()
endif()

if(TARGET SDL2::SDL2)
    set(UPLINK_SDL2 SDL2::SDL2)
else()
    set(UPLINK_SDL2 SDL2::SDL2-static)
endif()

# ---- shared compile settings ---------------------------------------------------
add_library(uplink_build_settings INTERFACE)
target_compile_definitions(uplink_build_settings INTERFACE
    USE_SDL
    USE_FTGL
    SDL_MAIN_HANDLED                     # keep Uplink's own main()/WinMain()
    $<$<PLATFORM_ID:Windows>:WIN32 _WINDOWS WINVER=0x0A00 _WIN32_WINNT=0x0A00 _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE _WINSOCK_DEPRECATED_NO_WARNINGS NOMINMAX>
    $<$<CONFIG:Debug>:_DEBUG>)
if(MSVC)
    target_compile_options(uplink_build_settings INTERFACE
        /MP /W1 /permissive /source-charset:windows-1252
        /D_HAS_STD_BYTE=0          # "using namespace std" + <windows.h> 'byte' clash under C++17
        /wd4996 /wd4244 /wd4267 /wd4305)
else()
    # The 2001-era code relies on lax conversions; keep the build quiet and working
    # first, then tighten warnings per-subsystem as code is modernized.
    target_compile_options(uplink_build_settings INTERFACE
        -w
        $<$<COMPILE_LANGUAGE:CXX>:-fpermissive>
        -fno-strict-aliasing)
endif()

# ReImagined: memory-bug hunting build (Linux "linux-asan" preset, CI job). AddressSanitizer +
# UBSan, plus libstdc++ debug containers and iterators (_GLIBCXX_DEBUG: checked operator[],
# invalidated-iterator and bad-range detection).
option(UPLINK_SANITIZE "Build with AddressSanitizer, UBSan and libstdc++ debug iterators (GCC/Clang)" OFF)
if(UPLINK_SANITIZE AND NOT MSVC)
    target_compile_options(uplink_build_settings INTERFACE
        -fsanitize=address,undefined -fno-sanitize=vptr -fno-omit-frame-pointer)
    target_compile_definitions(uplink_build_settings INTERFACE _GLIBCXX_DEBUG _GLIBCXX_DEBUG_PEDANTIC)
    target_link_options(uplink_build_settings INTERFACE -fsanitize=address,undefined)
endif()

set(LIBDIR     "${CMAKE_CURRENT_SOURCE_DIR}/lib")
set(CONTRIBDIR "${CMAKE_CURRENT_SOURCE_DIR}/contrib")
set(SRCDIR     "${CMAKE_CURRENT_SOURCE_DIR}/uplink/src")

set(UPLINK_LIB_INCLUDES
    ${LIBDIR}/tosser ${LIBDIR}/mmgr ${LIBDIR}/common ${LIBDIR}/eclipse ${LIBDIR}/bungle
    ${LIBDIR}/gucci ${LIBDIR}/redshirt ${LIBDIR}/soundgarden ${LIBDIR}/vanbakel
    ${CONTRIBDIR})   # <unrar/sha1.h>

function(uplink_static_lib name)
    add_library(${name} STATIC ${ARGN})
    target_include_directories(${name} PUBLIC ${UPLINK_LIB_INCLUDES})
    target_link_libraries(${name} PUBLIC uplink_build_settings)
    set_target_properties(${name} PROPERTIES FOLDER "lib")
endfunction()

# ---- Introversion internal libraries (lib/) ------------------------------------
add_library(tosser INTERFACE)          # template containers, header-only
target_include_directories(tosser INTERFACE ${LIBDIR}/tosser)

uplink_static_lib(mmgr        ${LIBDIR}/mmgr/mmgr.cpp)
uplink_static_lib(bungle      ${LIBDIR}/bungle/bungle.cpp ${LIBDIR}/bungle/bungle_zip.cpp)   # ReImagined: D2-a mod archives
uplink_static_lib(eclipse     ${LIBDIR}/eclipse/animation.cpp ${LIBDIR}/eclipse/button.cpp ${LIBDIR}/eclipse/eclipse.cpp)
uplink_static_lib(gucci       ${LIBDIR}/gucci/gucci.cpp ${LIBDIR}/gucci/image.cpp ${LIBDIR}/gucci/gucci_sdl.cpp
                             ${LIBDIR}/gucci/gucci_utf8.cpp ${LIBDIR}/gucci/gucci_d3d11.cpp   # ReImagined: D1-core UTF-8 text path; D3D11 presenter (Windows)
                             ${LIBDIR}/gucci/ri_render.cpp ${LIBDIR}/gucci/ri_text.cpp      # ReImagined: batching renderer (render overhaul step 2)
                             ${LIBDIR}/gucci/ri_backend_gl.cpp ${LIBDIR}/gucci/ri_backend_d3d11.cpp)
uplink_static_lib(redshirt    ${LIBDIR}/redshirt/redshirt.cpp ${LIBDIR}/redshirt/hash.cpp)
uplink_static_lib(soundgarden ${LIBDIR}/soundgarden/soundgarden.cpp ${LIBDIR}/soundgarden/soundgarden_sdlmixer.cpp ${LIBDIR}/soundgarden/sgplaylist.cpp)
uplink_static_lib(vanbakel    ${LIBDIR}/vanbakel/task.cpp ${LIBDIR}/vanbakel/taskwrapper.cpp ${LIBDIR}/vanbakel/interface.cpp ${LIBDIR}/vanbakel/vanbakel.cpp ${LIBDIR}/vanbakel/cpumodel.cpp)

target_link_libraries(gucci       PUBLIC ${UPLINK_SDL2} ${UPLINK_FTGL} Freetype::Freetype TIFF::TIFF OpenGL::GL OpenGL::GLU)
if(WIN32)
    target_link_libraries(gucci PUBLIC d3d11 dxgi)   # ReImagined: D3D11 presenter
endif()
target_link_libraries(soundgarden PUBLIC ${UPLINK_SDL_MIXER} ${UPLINK_SDL2} $<$<BOOL:${UPLINK_WITH_MIKMOD}>:uplink_mikmod>)
target_link_libraries(redshirt    PUBLIC unrar_sha1)
target_link_libraries(bungle      PUBLIC ZLIB::ZLIB)        # ReImagined: D2-a, inflate for mod .zip files
target_link_libraries(eclipse     PUBLIC OpenGL::GL)

# ---- third-party code vendored in contrib/ that has no modern package -----------
add_library(unrar_sha1 STATIC ${CONTRIBDIR}/unrar/sha1.cpp)    # SHA1 for save/config checks
target_include_directories(unrar_sha1 PUBLIC ${CONTRIBDIR} ${CONTRIBDIR}/unrar)
target_link_libraries(unrar_sha1 PUBLIC uplink_build_settings)
set_target_properties(unrar_sha1 PROPERTIES FOLDER "contrib")
if(MSVC)
    # ReImagined: contrib/unrar/raros.h does the VC6 "#define for if (0) ; else for" scoping
    # hack, which modern MSVC's STL rejects (xkeycheck.h C1189). Allow it here instead of
    # editing the vendored header; the macro is semantically a no-op on conforming compilers.
    # PUBLIC because redshirt/uplink include <unrar/sha1.h> -> raros.h too.
    target_compile_definitions(unrar_sha1 PUBLIC _ALLOW_KEYWORD_MACROS)
endif()

file(GLOB TCP4U_SOURCES ${CONTRIBDIR}/tcp4u.331/src/*.c)        # multi-monitor networking
add_library(tcp4u STATIC ${TCP4U_SOURCES})
target_include_directories(tcp4u PUBLIC ${CONTRIBDIR}/tcp4u.331/Include PRIVATE ${CONTRIBDIR}/tcp4u.331/src)
target_link_libraries(tcp4u PUBLIC uplink_build_settings $<$<PLATFORM_ID:Windows>:ws2_32>)
if(WIN32)
    target_compile_definitions(tcp4u PRIVATE _WINDOWS)
else()
    target_compile_definitions(tcp4u PRIVATE UNIX ${CMAKE_SYSTEM_NAME})
endif()
set_target_properties(tcp4u PROPERTIES FOLDER "contrib")

set(IRCLIB_SOURCES ${CONTRIBDIR}/irclib/irc.cpp ${CONTRIBDIR}/irclib/socket.cpp ${CONTRIBDIR}/irclib/CrossThreadsMessagingDevice.cpp)
if(NOT WIN32)
    list(APPEND IRCLIB_SOURCES ${CONTRIBDIR}/irclib/linux/windows.cpp ${CONTRIBDIR}/irclib/linux/missing.cpp ${CONTRIBDIR}/irclib/linux/winsock.cpp)
endif()
add_library(irclib STATIC ${IRCLIB_SOURCES})
target_include_directories(irclib PUBLIC ${CONTRIBDIR}/irclib $<$<NOT:$<PLATFORM_ID:Windows>>:${CONTRIBDIR}/irclib/linux> PRIVATE ${LIBDIR}/mmgr)
target_link_libraries(irclib PUBLIC uplink_build_settings $<$<PLATFORM_ID:Windows>:ws2_32>)
if(NOT WIN32)
    find_package(Threads REQUIRED)
    target_link_libraries(irclib PUBLIC Threads::Threads)
endif()
set_target_properties(irclib PROPERTIES FOLDER "contrib")

# ---- the game ------------------------------------------------------------------
file(GLOB_RECURSE UPLINK_SOURCES CONFIGURE_DEPENDS ${SRCDIR}/*.cpp ${SRCDIR}/*.h)
list(FILTER UPLINK_SOURCES EXCLUDE REGEX "/app/resizex\\.cpp$")   # GLUT/X11 relic, unused
list(FILTER UPLINK_SOURCES EXCLUDE REGEX "/version\\.cpp$")       # standalone version printer
if(WIN32)
    list(FILTER UPLINK_SOURCES EXCLUDE REGEX "/app/binreloc\\.(cpp|h)$")
    list(APPEND UPLINK_SOURCES ${SRCDIR}/resources.rc)
else()
    list(FILTER UPLINK_SOURCES EXCLUDE REGEX "/(ExceptionHandler|GetWinVer|MiniVersion|stdafx)\\.(cpp|h)$")
endif()

add_executable(uplink WIN32 ${UPLINK_SOURCES})
target_include_directories(uplink PRIVATE ${SRCDIR})
target_compile_definitions(uplink PRIVATE ${UPLINK_EDITION} $<$<BOOL:${UPLINK_CHEATS}>:CHEATMODES_ENABLED>)
# ReImagined (GW-5): route glScissor / glLineWidth through gucci so they follow the
# sharp-scaling render scale (see lib/gucci/gucci_pixel.h). Game sources only.
# The render overhaul's ri_* shim lives there too, so every target that draws needs it (vanbakel
# draws the CPU usage panel).
foreach(target uplink vanbakel)
    if(MSVC)
        target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/FI${LIBDIR}/gucci/gucci_pixel.h>")
    else()
        target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${LIBDIR}/gucci/gucci_pixel.h>")
    endif()
endforeach()
target_link_libraries(uplink PRIVATE
    uplink_build_settings tosser
    soundgarden gucci eclipse vanbakel redshirt bungle mmgr
    tcp4u irclib unrar_sha1
    ${UPLINK_SDL_MIXER} ${UPLINK_SDL2} ${UPLINK_FTGL} Freetype::Freetype TIFF::TIFF
    OpenGL::GL OpenGL::GLU
    $<$<PLATFORM_ID:Windows>:dbghelp winmm ws2_32 version>)
source_group(TREE ${SRCDIR} FILES ${UPLINK_SOURCES})
set_target_properties(uplink PROPERTIES
    OUTPUT_NAME "uplink"
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:uplink>"
    VS_DEBUGGER_COMMAND_ARGUMENTS "")
set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT uplink)

# ReImagined (D2-a): loose game content that ships next to the exe and is
# required to run: data/ (software, hardware and gateway location tables as
# JSON), mods/ (shipped mods, empty for now) and mods-examples/ (the example
# mod; copy it into the user mods folder to try it). Re-copied on every build
# so edits to the JSON files show up without relinking.
add_custom_target(uplink_content ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/uplink/content" "$<TARGET_FILE_DIR:uplink>"
    COMMENT "Staging ReImagined game content (data/, mods/)")
add_dependencies(uplink uplink_content)   # so building just "uplink" (F5 in Visual Studio) stages it too
install(DIRECTORY uplink/content/ DESTINATION .)

# Stage game data so F5 in Visual Studio "just runs".
if(UPLINK_STAGE_DATA)
    file(GLOB UPLINK_DATA_FILES "${UPLINK_DATA_DIR}/*.dat")
    if(UPLINK_DATA_FILES)
        add_custom_command(TARGET uplink POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${UPLINK_DATA_FILES} "$<TARGET_FILE_DIR:uplink>"
            COMMENT "Staging Uplink .dat data files")
    else()
        message(WARNING "No .dat files found in UPLINK_DATA_DIR='${UPLINK_DATA_DIR}'. "
                        "Point it at your Uplink install to run the game.")
    endif()
endif()

# ReImagined (D1-core): ship the locale files next to the exe.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/locales")
    add_custom_command(TARGET uplink POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/locales" "$<TARGET_FILE_DIR:uplink>/locales"
        COMMENT "Staging locale files")
    install(DIRECTORY locales DESTINATION .)
endif()

# On Windows, vcpkg's applocal step copies SDL2.dll, SDL2_mixer.dll, etc. next to the exe.
install(TARGETS uplink RUNTIME DESTINATION .)

# ---- ReImagined: localization unit tests (D1-core) --------------------------------
# Standalone: links only the localization core, the JSON reader and gucci's UTF-8 helpers.
include(CTest)
add_executable(localization_test
    tests/localization/localization_test.cpp
    ${SRCDIR}/reimagined/localization/localization.cpp
    ${SRCDIR}/reimagined/localization/ut_json.cpp
    ${LIBDIR}/gucci/gucci_utf8.cpp)
target_include_directories(localization_test PRIVATE ${SRCDIR} ${LIBDIR}/gucci)
target_link_libraries(localization_test PRIVATE uplink_build_settings)
set_target_properties(localization_test PROPERTIES FOLDER "tests")
add_test(NAME localization COMMAND localization_test)
