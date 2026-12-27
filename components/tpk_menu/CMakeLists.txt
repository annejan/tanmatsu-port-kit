# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# One menu for the emulators: rows, options, files, a question, the keys; by
# keyboard, gamepad and mouse. MIT, with the letters of Saira Regular
# (src/tpk_menu_font.c: OFL-1.1 AND MIT). No GPL code in this component.
set(srcs "src/tpk_menu.c" "src/tpk_menu_draw.c" "src/tpk_menu_font.c")
if(CONFIG_TPK_MENU_BADGE)
    list(APPEND srcs "src/tpk_menu_badge.c")
endif()

idf_component_register(
	SRCS
		${srcs}
	INCLUDE_DIRS
		"include"
	REQUIRES
		badge-bsp
		tpk_badge_hid
	PRIV_REQUIRES
		esp_timer
		freertos
)
