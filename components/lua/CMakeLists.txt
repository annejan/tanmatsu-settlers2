# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
# Lua 5.3.6 (submodule lua/, MIT). LUA_32BITS changes the size of lua_Number: Lua and everything that
# includes its headers must see it, so it is public.
file(GLOB srcs ${CMAKE_CURRENT_SOURCE_DIR}/lua/l*.c)
list(FILTER srcs EXCLUDE REGEX "/(lua|luac|ltests)\\.c$")
idf_component_register(SRCS ${srcs} INCLUDE_DIRS lua)
target_compile_options(${COMPONENT_LIB} PRIVATE -w -Os)
target_compile_definitions(${COMPONENT_LIB} PUBLIC LUA_32BITS)
