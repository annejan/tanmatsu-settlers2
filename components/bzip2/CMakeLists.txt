# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
# bzip2 1.0.8 (submodule bzip2/): the engine packs maps and savegames with it.
set(srcs)
foreach(f blocksort huffman crctable randtable compress decompress bzlib)
    list(APPEND srcs bzip2/${f}.c)
endforeach()
idf_component_register(SRCS ${srcs} INCLUDE_DIRS bzip2)
target_compile_options(${COMPONENT_LIB} PRIVATE -w -Os)
target_compile_definitions(${COMPONENT_LIB} PRIVATE BZ_NO_STDIO)
