# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# What the badge build (CMakeLists.txt here) and the host build (host/ in the
# repository) share: s2_engine(<folder>) makes the engine tree with overlay.py
# and sets S2_ENGINE_SRCS, S2_PORT_SRCS, S2_BOOST_SRCS, S2_INCLUDES,
# S2_AFTER_INCLUDES, S2_DEFINES.

set(S2_HERE ${CMAKE_CURRENT_LIST_DIR})

macro(s2_engine tree)
    find_program(S2_PYTHON NAMES python3 python REQUIRED)
    execute_process(COMMAND ${S2_PYTHON} ${S2_HERE}/overlay.py ${tree} RESULT_VARIABLE s2_result)
    if(NOT s2_result EQUAL 0)
        message(FATAL_ERROR "overlay.py failed")
    endif()
    file(GLOB_RECURSE s2_inputs CONFIGURE_DEPENDS ${S2_HERE}/port/overlay/* ${S2_HERE}/patches/*.py)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${S2_HERE}/overlay.py ${s2_inputs})
    file(STRINGS ${tree}/sources.txt s2_rel)
    set(S2_ENGINE_SRCS)
    foreach(rel ${s2_rel})
        list(APPEND S2_ENGINE_SRCS ${tree}/${rel})
    endforeach()

    # The port's own files that the PC can compile too.
    file(GLOB S2_PORT_SRCS CONFIGURE_DEPENDS ${S2_HERE}/port/platform/*.c ${S2_HERE}/port/platform/*.cpp
         ${S2_HERE}/port/render/*.c
         ${S2_HERE}/port/render/*.cpp ${S2_HERE}/port/terrain/*.cpp)
    # The copy of the terrain: a DMA on the badge, a stand-in for tests on the PC.
    if(ESP_PLATFORM)
        list(APPEND S2_PORT_SRCS ${S2_HERE}/port/terrain/badge/terr_dma.cpp)
    else()
        list(APPEND S2_PORT_SRCS ${S2_HERE}/port/terrain/pc/terr_dma.cpp)
    endif()

    set(S2_BOOST ${S2_HERE}/../boost/boost_1_86_0)
    file(GLOB S2_BOOST_FS_SRCS ${S2_BOOST}/libs/filesystem/src/*.cpp)
    file(GLOB S2_BOOST_NOWIDE_SRCS ${S2_BOOST}/libs/nowide/src/*.cpp)
    set_property(SOURCE ${S2_BOOST_FS_SRCS} APPEND PROPERTY COMPILE_OPTIONS -std=gnu++20 -I${S2_BOOST}/libs/filesystem/src)
    set_property(SOURCE ${S2_BOOST_FS_SRCS} APPEND PROPERTY COMPILE_DEFINITIONS BOOST_FILESYSTEM_SOURCE)
    # FAT has no inode numbers. statx() is Linux only: without it the PC runs the badge's code.
    set_property(SOURCE ${S2_BOOST}/libs/filesystem/src/operations.cpp APPEND PROPERTY COMPILE_OPTIONS
        -include ${S2_HERE}/port/shim/fat_identity.h -DBOOST_FILESYSTEM_DISABLE_STATX)
    set(S2_BOOST_SRCS ${S2_BOOST_FS_SRCS} ${S2_BOOST_NOWIDE_SRCS})

    set(S2_INCLUDES ${S2_HERE}/port/shim ${S2_HERE}/port/gen ${S2_HERE}/port/render ${S2_HERE}/port/terrain
        ${S2_HERE}/port/platform ${S2_BOOST} ${tree}/external/kaguya/include)
    foreach(d libs/common/include libs/driver/include libs/libGamedata libs/rttrConfig/src
              libs/s25main external/libendian/include external/libendian/src external/liblobby/include
              external/liblobby/src external/libsiedler2/include external/libsiedler2/src
              external/libutil/libs/common/include external/libutil/libs/common/src
              external/libutil/libs/log/include external/libutil/libs/log/src
              external/libutil/libs/network/include external/libutil/libs/network/src
              external/mygettext/include external/mygettext/src)
        list(APPEND S2_INCLUDES ${tree}/${d})
    endforeach()
    # Files that upstream names without their folder. Last, because some have the names of system headers.
    set(S2_AFTER_INCLUDES)
    foreach(d external/libutil/libs/common/include/s25util external/libutil/libs/log/include/s25util
              external/libutil/libs/network/include/s25util external/libsiedler2/include/libsiedler2
              external/liblobby/include/liblobby external/libendian/include/libendian
              external/mygettext/include/mygettext libs/driver/include/driver)
        list(APPEND S2_AFTER_INCLUDES "SHELL:-idirafter ${tree}/${d}")
    endforeach()
    set(S2_DEFINES NDEBUG LUA_32BITS BOOST_ALL_NO_LIB)
endmacro()
