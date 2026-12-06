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
    ${RI_SRC}/reimagined/core/notifyregistry.cpp
)
target_include_directories(ri_core_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_core_tests PRIVATE /W4)
else()
    target_compile_options(ri_core_tests PRIVATE -Wall -Wextra)
endif()

add_executable(ri_a3_tests
    test_saveslots.cpp
    ${RI_SRC}/reimagined/saveslots/slotfiles.cpp
    ${RI_SRC}/reimagined/stats/lifestats.cpp
    ${RI_SRC}/reimagined/platform/atomicfile.cpp
)
target_include_directories(ri_a3_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_a3_tests PRIVATE /W4)
else()
    target_compile_options(ri_a3_tests PRIVATE -Wall -Wextra)
endif()

add_executable(ri_a4_tests
    test_routes.cpp
    ${RI_SRC}/reimagined/routes/routes.cpp
    ${RI_SRC}/reimagined/core/registrar.cpp
    ${RI_SRC}/reimagined/core/saveext.cpp
)
target_include_directories(ri_a4_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_a4_tests PRIVATE /W4)
else()
    target_compile_options(ri_a4_tests PRIVATE -Wall -Wextra)
endif()

add_executable(ri_a5_tests
    test_notes.cpp
    ${RI_SRC}/reimagined/notes/notes.cpp
    ${RI_SRC}/reimagined/core/registrar.cpp
    ${RI_SRC}/reimagined/core/saveext.cpp
)
target_include_directories(ri_a5_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_a5_tests PRIVATE /W4)
else()
    target_compile_options(ri_a5_tests PRIVATE -Wall -Wextra)
endif()

add_executable(ri_b5_tests
    test_market.cpp
    ${RI_SRC}/reimagined/market/market.cpp
)
target_include_directories(ri_b5_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_b5_tests PRIVATE /W4)
else()
    target_compile_options(ri_b5_tests PRIVATE -Wall -Wextra)
endif()

add_executable(ri_b2_tests
    test_security.cpp
    ${RI_SRC}/reimagined/security/puzzlelogic.cpp
    ${RI_SRC}/reimagined/security/securitydefs.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_b2_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_b2_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_b2_tests PRIVATE /W4)
else()
    target_compile_options(ri_b2_tests PRIVATE -Wall -Wextra)
endif()

add_executable(ri_a7_tests
    test_taskmanager.cpp
    ${RI_SRC}/reimagined/taskmanager/taskmodel.cpp
    ${RI_SRC}/reimagined/taskmanager/softwarerules.cpp
    ${RI_SRC}/reimagined/taskmanager/dnsrules.cpp
    ${RI_SRC}/reimagined/taskmanager/devicerules.cpp
    ${RI_SRC}/reimagined/c3/taprules.cpp
    ${RI_SRC}/reimagined/c3/serules.cpp
    ${RI_SRC}/reimagined/world/phonerules.cpp
    ${RI_SRC}/../../lib/vanbakel/cpumodel.cpp
)
target_include_directories(ri_a7_tests PRIVATE ${RI_SRC} ${RI_SRC}/../../lib)
if(MSVC)
    target_compile_options(ri_a7_tests PRIVATE /W4)
else()
    target_compile_options(ri_a7_tests PRIVATE -Wall -Wextra)
endif()

# A10 achievements framework and stats rows
add_executable(ri_a10_tests
    test_achievements.cpp
    ${RI_SRC}/reimagined/achievements/achievements.cpp
    ${RI_SRC}/reimagined/achievements/statsrows.cpp
    ${RI_SRC}/reimagined/stats/lifestats.cpp
    ${RI_SRC}/reimagined/platform/atomicfile.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_a10_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_a10_tests PRIVATE /W4)
else()
    target_compile_options(ri_a10_tests PRIVATE -Wall -Wextra)
endif()

# D3 hi-res map naming (stubs redshirt's RsArchiveFileLayer)
add_executable(ri_d3_tests
    test_worldmap_hd.cpp
    ${RI_SRC}/reimagined/worldmap/worldmap_hd.cpp
)
target_include_directories(ri_d3_tests PRIVATE ${RI_SRC} ${RI_SRC}/../../lib/redshirt)
if(MSVC)
    target_compile_options(ri_d3_tests PRIVATE /W4)
else()
    target_compile_options(ri_d3_tests PRIVATE -Wall -Wextra)
endif()

add_executable(ri_b6_tests
    test_missions.cpp
    ${RI_SRC}/reimagined/missions/missiondata.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_b6_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_b6_tests PRIVATE /W4)
else()
    target_compile_options(ri_b6_tests PRIVATE -Wall -Wextra)
endif()

add_executable(ri_c3ai_tests
    test_daemon.cpp
    ${RI_SRC}/reimagined/daemon/daemon_lang.cpp
    ${RI_SRC}/reimagined/daemon/daemon_core.cpp
    ${RI_SRC}/reimagined/daemon/daemon_voice.cpp
)
target_include_directories(ri_c3ai_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_c3ai_tests PRIVATE /W4)
else()
    target_compile_options(ri_c3ai_tests PRIVATE -Wall -Wextra)
endif()

# C1 defensive gameplay rules and saved state, F-HEAT table, F-DIFF knobs
add_executable(ri_c1_tests
    test_defense.cpp
    ${RI_SRC}/reimagined/defense/defenserules.cpp
    ${RI_SRC}/reimagined/defense/threats.cpp
    ${RI_SRC}/reimagined/heat/heat.cpp
    ${RI_SRC}/reimagined/difficulty/difficulty.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_c1_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_c1_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_c1_tests PRIVATE /W4)
else()
    target_compile_options(ri_c1_tests PRIVATE -Wall -Wextra)
endif()

# PENTEST white hat contracts: rules, saved state and the shipped tuning
add_executable(ri_pentest_tests
    test_pentest.cpp
    ${RI_SRC}/reimagined/pentest/pentestrules.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_pentest_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_pentest_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_pentest_tests PRIVATE /W4)
else()
    target_compile_options(ri_pentest_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_pentest_tests COMMAND ri_pentest_tests)

# C5 one-off puzzle hacks: rules and shipped layouts
add_executable(ri_trading_tests
    test_trading.cpp
    ${RI_SRC}/reimagined/market/trading.cpp
    ${RI_SRC}/reimagined/market/market.cpp
)
target_include_directories(ri_trading_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_trading_tests PRIVATE /W4)
else()
    target_compile_options(ri_trading_tests PRIVATE -Wall -Wextra)
endif()

add_executable(ri_c5_tests
    test_puzzles.cpp
    ${RI_SRC}/reimagined/puzzles/c5logic.cpp
    ${RI_SRC}/reimagined/security/puzzlelogic.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_c5_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_c5_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_c5_tests PRIVATE /W4)
else()
    target_compile_options(ri_c5_tests PRIVATE -Wall -Wextra)
endif()

add_executable(ri_legibility_tests
    test_legibility.cpp
    ${RI_SRC}/reimagined/legibility/legrules.cpp
)
target_include_directories(ri_legibility_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_legibility_tests PRIVATE /W4)
else()
    target_compile_options(ri_legibility_tests PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_test(NAME ri_c1_tests COMMAND ri_c1_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
add_test(NAME ri_b5_tests COMMAND ri_b5_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
add_test(NAME ri_legibility_tests COMMAND ri_legibility_tests)
add_test(NAME ri_trading_tests COMMAND ri_trading_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
add_test(NAME ri_c3ai_tests COMMAND ri_c3ai_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
add_test(NAME ri_a7_tests COMMAND ri_a7_tests)
add_test(NAME ri_a5_tests COMMAND ri_a5_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
add_test(NAME ri_a3_tests COMMAND ri_a3_tests)
add_test(NAME ri_a4_tests COMMAND ri_a4_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
add_test(NAME ri_b2_tests COMMAND ri_b2_tests)
add_test(NAME ri_b6_tests COMMAND ri_b6_tests)
add_test(NAME ri_core_tests COMMAND ri_core_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
add_test(NAME ri_a10_tests COMMAND ri_a10_tests)
add_test(NAME ri_d3_tests COMMAND ri_d3_tests)
add_test(NAME ri_c5_tests COMMAND ri_c5_tests)

# F-COND, F-MAIL, F-BEATS: the condition language, correspondence and story engine rules
set(RI_STORY_SOURCES
    ${RI_SRC}/reimagined/cond/cond.cpp
    ${RI_SRC}/reimagined/story/actions.cpp
    ${RI_SRC}/reimagined/story/storyrules.cpp
    ${RI_SRC}/reimagined/corresp/mailtemplate.cpp
    ${RI_SRC}/reimagined/corresp/replies.cpp
    ${RI_SRC}/reimagined/corresp/corresp.cpp
    ${RI_SRC}/reimagined/corresp/phonecall.cpp
    ${RI_SRC}/reimagined/world/phonerules.cpp
    ${RI_SRC}/reimagined/stats/lifestats.cpp
    ${RI_SRC}/reimagined/platform/atomicfile.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
    ${RI_SRC}/reimagined/core/registrar.cpp
)
foreach(t cond corresp story)
    add_executable(ri_${t}_tests test_${t}.cpp ${RI_STORY_SOURCES})
    target_include_directories(ri_${t}_tests PRIVATE ${RI_SRC})
    target_compile_definitions(ri_${t}_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
    if(MSVC)
        target_compile_options(ri_${t}_tests PRIVATE /W4)
    else()
        target_compile_options(ri_${t}_tests PRIVATE -Wall -Wextra)
    endif()
    add_test(NAME ri_${t}_tests COMMAND ri_${t}_tests)
endforeach()

# B3: New Game+ rules (profile file, levels, perk slots, world overlay)
add_executable(ri_ngplus_tests test_ngplus.cpp ${RI_SRC}/reimagined/ngplus/ngrules.cpp ${RI_SRC}/reimagined/platform/atomicfile.cpp)
target_include_directories(ri_ngplus_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_ngplus_tests PRIVATE /W4)
else()
    target_compile_options(ri_ngplus_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_ngplus_tests COMMAND ri_ngplus_tests)

# C6: difficulty presets, knob limits, latched tables, lowering
add_executable(ri_c6_tests
    test_difficulty.cpp
    ${RI_SRC}/reimagined/difficulty/difficulty.cpp
    ${RI_SRC}/reimagined/difficulty/difficultyrules.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_c6_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_c6_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_c6_tests PRIVATE /W4)
else()
    target_compile_options(ri_c6_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_c6_tests COMMAND ri_c6_tests)

# P7: polish bundle (changelog data, text search)
add_executable(ri_p7_tests
    test_polish.cpp
    ${RI_SRC}/reimagined/polish/polish.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_p7_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_p7_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_p7_tests PRIVATE /W4)
else()
    target_compile_options(ri_p7_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_p7_tests COMMAND ri_p7_tests)

# C6-b: manual topics
add_executable(ri_c6b_tests
    test_manual.cpp
    ${RI_SRC}/reimagined/tutorial/manualdata.cpp
    ${RI_SRC}/reimagined/tutorial/tutorialrules.cpp
    ${RI_SRC}/reimagined/cond/cond.cpp
    ${RI_SRC}/reimagined/core/registrar.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_c6b_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_c6b_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_c6b_tests PRIVATE /W4)
else()
    target_compile_options(ri_c6b_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_c6b_tests COMMAND ri_c6b_tests)

# C6 opening-day backgrounds (the chain itself is covered by ri_story_tests and the opening smoke)
add_executable(ri_opening_tests
    test_opening.cpp
    ${RI_SRC}/reimagined/opening/openingrules.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_opening_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_opening_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_opening_tests PRIVATE /W4)
else()
    target_compile_options(ri_opening_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_opening_tests COMMAND ri_opening_tests)

# C7: ransomware, botnet, supply-chain implant rules, tuning data, saves, pacing
add_executable(ri_c7_tests
    test_c7.cpp
    ${RI_SRC}/reimagined/c7/c7rules.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_c7_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_c7_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_c7_tests PRIVATE /W4)
else()
    target_compile_options(ri_c7_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_c7_tests COMMAND ri_c7_tests)

# C7 extortion: five-stage ransom case rules (reserve, negotiation, responses, leaks), saves, pacing
add_executable(ri_c7x_tests
    test_extortion.cpp
    ${RI_SRC}/reimagined/c7/extortion.cpp
    ${RI_SRC}/reimagined/c7/c7rules.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_c7x_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_c7x_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_c7x_tests PRIVATE /W4)
else()
    target_compile_options(ri_c7x_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_c7x_tests COMMAND ri_c7x_tests)

# C8: dirty money, crypto tumbler, credential stuffing, exchange (design/C8_UNDERGROUND.md)
add_executable(ri_c8_tests
    test_underground.cpp
    ${RI_SRC}/reimagined/c8/c8rules.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_c8_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_c8_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_c8_tests PRIVATE /W4)
else()
    target_compile_options(ri_c8_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_c8_tests COMMAND ri_c8_tests)

# HW: modern hardware model (CPUs, GPUs, RAM, gateway platforms) and the shipped hardware data
add_executable(ri_hw_tests
    test_hardware.cpp
    ${RI_SRC}/reimagined/hardware/hwmodel.cpp
    ${RI_SRC}/reimagined/hardware/hwpresets.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_hw_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_hw_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_hw_tests PRIVATE /W4)
else()
    target_compile_options(ri_hw_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_hw_tests COMMAND ri_hw_tests)

# GW-2: theme fonts (theme.txt "Font" lines)
add_executable(ri_gw2_tests
    test_themefonts.cpp
    ${RI_SRC}/reimagined/ui/themefonts.cpp
)
target_include_directories(ri_gw2_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_gw2_tests PRIVATE /W4)
else()
    target_compile_options(ri_gw2_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_gw2_tests COMMAND ri_gw2_tests)

# GW-3: theme style switches (theme.txt "Style" lines)
add_executable(ri_gw3_tests
    test_themestyle.cpp
    ${RI_SRC}/reimagined/ui/themestyle.cpp
)
target_include_directories(ri_gw3_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_gw3_tests PRIVATE /W4)
else()
    target_compile_options(ri_gw3_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_gw3_tests COMMAND ri_gw3_tests)

# ZephyrOS shell: dock, menu bar and window chrome layout, app registry (ZEPHYR.md)
add_executable(ri_zephyr_tests
    test_zephyr.cpp
    ${RI_SRC}/reimagined/zephyr/zlayout.cpp
    ${RI_SRC}/reimagined/zephyr/zapps.cpp
    ${RI_SRC}/reimagined/core/registrar.cpp
)
target_include_directories(ri_zephyr_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_zephyr_tests PRIVATE /W4)
else()
    target_compile_options(ri_zephyr_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_zephyr_tests COMMAND ri_zephyr_tests)

# Bounce routing: knowledge, quality, planner, outages (design/BOUNCE_ROUTING.md)
add_executable(ri_bounce_tests
    test_bounce.cpp
    ${RI_SRC}/reimagined/bounce/bouncerules.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_bounce_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_bounce_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_bounce_tests PRIVATE /W4)
else()
    target_compile_options(ri_bounce_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_bounce_tests COMMAND ri_bounce_tests)

# Batch 6: crash-safe writes (atomic replace, leftover .tmp, lifetime stats file)
add_executable(ri_atomic_tests
    test_atomicfile.cpp
    ${RI_SRC}/reimagined/platform/atomicfile.cpp
    ${RI_SRC}/reimagined/stats/lifestats.cpp
)
target_include_directories(ri_atomic_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_atomic_tests PRIVATE /W4)
else()
    target_compile_options(ri_atomic_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_atomic_tests COMMAND ri_atomic_tests)

# Batch 4: economy pacing (line plans, fixer, fronts, employer chains; docs/reimagined/ECONOMY.md)
add_executable(ri_econ_tests
    test_econ.cpp
    ${RI_SRC}/reimagined/economy/econrules.cpp
    ${RI_SRC}/reimagined/economy/econstate.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_econ_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_econ_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_econ_tests PRIVATE /W4)
else()
    target_compile_options(ri_econ_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_econ_tests COMMAND ri_econ_tests)

# E5: endgame goals (leaderboard, titles, legacy, Hall of Agents) and New Game+ variants
add_executable(ri_endgame_tests
    test_endgame.cpp
    ${RI_SRC}/reimagined/endgame/endgamerules.cpp
    ${RI_SRC}/reimagined/platform/atomicfile.cpp
    ${RI_SRC}/reimagined/difficulty/difficultyrules.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_endgame_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_endgame_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_endgame_tests PRIVATE /W4)
else()
    target_compile_options(ri_endgame_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_endgame_tests COMMAND ri_endgame_tests)

# Batch 3: persistent named rivals, roster validation, pacing caps and save round trip
add_executable(ri_rivals_tests
    test_rivals.cpp
    ${RI_SRC}/reimagined/rivals/rivalrules.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_rivals_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_rivals_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_rivals_tests PRIVATE /W4)
else()
    target_compile_options(ri_rivals_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_rivals_tests COMMAND ri_rivals_tests)

# Rival goals: goals, targeting, traces and the save payload
add_executable(ri_rivalgoals_tests
    test_rivalgoals.cpp
    ${RI_SRC}/reimagined/rivals/rivalgoals.cpp
    ${RI_SRC}/reimagined/rivals/rivalintel.cpp
    ${RI_SRC}/reimagined/rivals/rivalrules.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_rivalgoals_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_rivalgoals_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_rivalgoals_tests PRIVATE /W4)
else()
    target_compile_options(ri_rivalgoals_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_rivalgoals_tests COMMAND ri_rivalgoals_tests)

# Cover-ups: case file scrubbing and fall guys (rules, shipped data, heat floor helpers, save round trip)
add_executable(ri_coverup_tests
    test_coverup.cpp
    ${RI_SRC}/reimagined/coverup/coverrules.cpp
    ${RI_SRC}/reimagined/heat/heat.cpp
    ${RI_SRC}/reimagined/data/rijson.cpp
)
target_include_directories(ri_coverup_tests PRIVATE ${RI_SRC})
target_compile_definitions(ri_coverup_tests PRIVATE RI_CONTENT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../uplink/content")
if(MSVC)
    target_compile_options(ri_coverup_tests PRIVATE /W4)
else()
    target_compile_options(ri_coverup_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_coverup_tests COMMAND ri_coverup_tests)

# Data buy-back: selling a destroyed contract file back to its owner (rules, save round trip)
add_executable(ri_buyback_tests
    test_buyback.cpp
    ${RI_SRC}/reimagined/buyback/buybackrules.cpp
)
target_include_directories(ri_buyback_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_buyback_tests PRIVATE /W4)
else()
    target_compile_options(ri_buyback_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_buyback_tests COMMAND ri_buyback_tests)

# Living economy backbone (docs/reimagined/WORLDECON.md)
add_executable(ri_worldecon_tests
    test_worldecon.cpp
    ${RI_SRC}/reimagined/worldecon/worldecon.cpp
    ${RI_SRC}/reimagined/market/market.cpp
)
target_include_directories(ri_worldecon_tests PRIVATE ${RI_SRC})
if(MSVC)
    target_compile_options(ri_worldecon_tests PRIVATE /W4)
else()
    target_compile_options(ri_worldecon_tests PRIVATE -Wall -Wextra)
endif()
add_test(NAME ri_worldecon_tests COMMAND ri_worldecon_tests)

# Trace pursuit rules (docs/reimagined/PURSUIT.md)
add_executable(ri_pursuit_tests
    test_pursuit.cpp
    ${RI_SRC}/reimagined/pursuit/pursuitrules.cpp
)
target_include_directories(ri_pursuit_tests PRIVATE ${RI_SRC})
add_test(NAME ri_pursuit_tests COMMAND ri_pursuit_tests)
