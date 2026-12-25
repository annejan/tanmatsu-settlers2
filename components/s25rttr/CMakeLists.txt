# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Return to the Roots, the open-source engine for The Settlers II, as an
# ESP-IDF component. s25client/ is the unchanged upstream (a git submodule);
# overlay.py makes the tree that is compiled from it, from patches/ and from
# port/overlay/. sources.cmake has what this build shares with host/.
set(requires esp_timer esp_app_format esp_driver_dma esp_mm esp_pm esp_psram pthread fatfs lwip badge-bsp lua bzip2
    tpk_display tpk_audio tpk_sdlog tpk_crashlog tpk_badge_hid tpk_profiler)

# ESP-IDF reads this file twice; the first pass must make nothing.
if(CMAKE_BUILD_EARLY_EXPANSION)
    idf_component_register(INCLUDE_DIRS port PRIV_REQUIRES ${requires})
    return()
endif()

include(${CMAKE_CURRENT_LIST_DIR}/sources.cmake)
s2_engine(${CMAKE_CURRENT_BINARY_DIR}/engine)
file(GLOB badge_srcs CONFIGURE_DEPENDS port/badge/*.c port/badge/*.cpp port/audio/*.cpp)

idf_component_register(
    SRCS ${S2_ENGINE_SRCS} ${S2_BOOST_SRCS} ${S2_PORT_SRCS} ${badge_srcs} stb/stb_vorbis.c
    INCLUDE_DIRS port
    PRIV_INCLUDE_DIRS ${S2_INCLUDES} stb
    PRIV_REQUIRES ${requires}
    LDFRAGMENTS linker.lf
)
target_compile_definitions(${COMPONENT_LIB} PRIVATE ${S2_DEFINES})

# uint32_t is "unsigned long" on this compiler. The engine expects "unsigned
# int" (overloads, std::max, Lua conversions). Every C++ file that shares
# functions with the engine needs these flags: the mangled names differ.
target_compile_options(${COMPONENT_LIB} PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-U__UINT32_TYPE__ \"-D__UINT32_TYPE__=unsigned int\" -U__INT32_TYPE__ -D__INT32_TYPE__=int>"
    "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${S2_HERE}/port/gen/prefix.h>"
    ${S2_AFTER_INCLUDES})

# Upstream's code is not ours to fix: no warnings for it. Small code first:
# the app must stay under 50 AppFS pages (3200 KB).
set_property(SOURCE ${S2_ENGINE_SRCS} APPEND PROPERTY COMPILE_OPTIONS -w -std=gnu++17 -Os -msave-restore)
# The way of every sprite to the picture, and what the longest steps of the computer players spend their time in
set(s2_hot)
foreach(f ogl/glSmartBitmap ogl/rd_sprites ogl/glArchivItem_Bitmap pathfinding/FreePathFinder ai/aijh/AIResourceMap)
    list(APPEND s2_hot ${CMAKE_CURRENT_BINARY_DIR}/engine/libs/s25main/${f}.cpp)
endforeach()
set_property(SOURCE ${s2_hot} APPEND PROPERTY COMPILE_OPTIONS -O2 -mno-save-restore)
set_property(SOURCE ${S2_BOOST_SRCS} APPEND PROPERTY COMPILE_OPTIONS -w -Os -msave-restore)
set_property(SOURCE ${S2_BOOST_NOWIDE_SRCS} ${S2_PORT_SRCS} ${badge_srcs} APPEND PROPERTY COMPILE_OPTIONS
    $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17>)
# Runs once a picture at most
set(s2_cool ${S2_PORT_SRCS} ${badge_srcs})
list(FILTER s2_cool INCLUDE REGEX "port/(platform|badge)/[^/]*\\.cpp$")
set_property(SOURCE ${s2_cool} APPEND PROPERTY COMPILE_OPTIONS -Os -msave-restore)
set_property(SOURCE stb/stb_vorbis.c APPEND PROPERTY COMPILE_OPTIONS -w -O2)
# The two extra flags save about 8 % of the instructions of the terrain
set_property(SOURCE ${S2_HERE}/port/terrain/terr_core.cpp APPEND PROPERTY COMPILE_OPTIONS
    -O2 -fno-tree-scev-cprop -fno-ivopts)
set_property(SOURCE stb/stb_vorbis.c APPEND PROPERTY COMPILE_DEFINITIONS STB_VORBIS_NO_PUSHDATA_API)

foreach(sym __cxa_demangle exit)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=${sym}")
endforeach()
if(S2_RELEASE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE S2_RELEASE=1)
endif()
