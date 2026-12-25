# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The game on the PC: the same engine tree, port files and libraries as the
# badge build, in an SDL2 window of 800x480. For tests before the badge.
#   cmake -G Ninja -S host -B build/host && ninja -C build/host
#   S2_ROOT=<folder with S2 and RTTR> build/host/settlers2
# S2_SCRIPT=<file> plays a test, see VideoHost.cpp. ninja rd2d_test makes the
# renderer's own test.
# -DS2_M32=ON builds 32-bit code: the type sizes of the badge. Only the target
# s2engine then, because there is no 32-bit SDL2.
cmake_minimum_required(VERSION 3.16)
project(settlers2_host C CXX)
option(S2_M32 "32-bit code" OFF)
option(S2_SANITIZE "address and undefined behaviour checks" OFF)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
set(CMAKE_CXX_STANDARD 17)
set(TOP ${CMAKE_CURRENT_LIST_DIR}/..)
include(${TOP}/components/s25rttr/sources.cmake)
s2_engine(${CMAKE_BINARY_DIR}/engine)
if(S2_M32)
    add_compile_options(-m32)
    add_link_options(-m32)
endif()
if(S2_SANITIZE)
    # Without vptr: it needs the type data of the classes that this build leaves out.
    add_compile_options(-fsanitize=address,undefined -fno-sanitize=vptr -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

file(GLOB lua_srcs ${TOP}/components/lua/lua/l*.c)
list(FILTER lua_srcs EXCLUDE REGEX "/(lua|luac|ltests)\\.c$")
set(bz_srcs)
foreach(f blocksort huffman crctable randtable compress decompress bzlib)
    list(APPEND bz_srcs ${TOP}/components/bzip2/bzip2/${f}.c)
endforeach()
file(GLOB host_srcs CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/*.cpp)
add_library(s2engine OBJECT ${S2_ENGINE_SRCS} ${S2_BOOST_SRCS} ${lua_srcs} ${bz_srcs})
if(S2_M32)
    set(not_all EXCLUDE_FROM_ALL)
endif()
add_executable(settlers2 ${not_all} ${S2_PORT_SRCS} ${host_srcs} $<TARGET_OBJECTS:s2engine>)
foreach(t s2engine settlers2)
    target_include_directories(${t} PRIVATE ${S2_INCLUDES} ${TOP}/components/lua/lua ${TOP}/components/bzip2/bzip2)
    target_compile_definitions(${t} PRIVATE ${S2_DEFINES} BZ_NO_STDIO S2_HOST=1)
    target_compile_options(${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-include${S2_HERE}/port/gen/prefix.h> ${S2_AFTER_INCLUDES})
endforeach()
target_compile_options(s2engine PRIVATE -w)
target_compile_options(settlers2 PRIVATE -Wall)
if(NOT S2_M32)
    find_package(SDL2 REQUIRED)
    target_link_libraries(settlers2 PRIVATE SDL2::SDL2 z)  # zlib: unpack.c
    if(S2_SANITIZE)
        # The sanitizer keeps functions that the linker drops otherwise, and these name the lobby that this build
        # leaves out.
        target_link_options(settlers2 PRIVATE -Wl,--warn-unresolved-symbols)
    endif()
endif()
target_link_options(settlers2 PRIVATE -Wl,--gc-sections -Wl,--wrap=__cxa_demangle)

add_executable(rd2d_test EXCLUDE_FROM_ALL test/rd2d_test.c ${S2_HERE}/port/render/rd2d.c)
target_include_directories(rd2d_test PRIVATE ${S2_HERE}/port/render)
