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
		pax-gfx
		s25rttr
		tpk_sdlog
		tpk_crashlog
	INCLUDE_DIRS
		"."
)
if(S2_RELEASE)
	target_compile_definitions(${COMPONENT_LIB} PRIVATE S2_RELEASE=1)
endif()
