# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
idf_component_register(
	SRCS
		"main.c"
	PRIV_REQUIRES
		esp_app_format
		fatfs
		nvs_flash
		badge-bsp
		s25rttr
		tpk_sdlog
		tpk_crashlog
	INCLUDE_DIRS
		"."
)
if(S2_RELEASE)
	target_compile_definitions(${COMPONENT_LIB} PRIVATE S2_RELEASE=1)
endif()

# What the badge part attaches to the engine without a change of its sources:
#   AudioDriverWrapper::loadDriver(std::string&)   port/audio/AudioTanmatsu.cpp
#   VideoDriverWrapper::clearScreen(), swapBuffers()   port/badge/s2_video.cpp
foreach(sym
		_ZN18AudioDriverWrapper10loadDriverERNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE
		_ZN18VideoDriverWrapper11clearScreenEv
		_ZN18VideoDriverWrapper11swapBuffersEv)
	target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=${sym}")
endforeach()
# bzip2 stands behind the engine in the link and asks for this function of the
# engine's part (port/platform/bz_error.cpp): without a word nobody looks back.
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--undefined=bz_internal_error")
