# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# The present path: PPA scale and rotate into the panel's two DPI
# framebuffers, from a task on core 1, with the flip on the panel's refresh
# signal. MIT: no GPL code in this component.
set(srcs "src/tpk_display.c")
if(CONFIG_TPK_DISPLAY_REFRESH_SIGNAL)
    list(APPEND srcs "src/tpk_panel_refresh.c")
endif()

idf_component_register(
	SRCS
		${srcs}
	INCLUDE_DIRS
		"include"
	REQUIRES
		esp_lcd
	PRIV_REQUIRES
		badge-bsp
		esp_driver_ppa
		esp_mm
		esp_timer
)

target_link_libraries(${COMPONENT_LIB} PRIVATE m)

if(CONFIG_TPK_DISPLAY_REFRESH_SIGNAL)
    # The DPI driver has one set of callbacks and the BSP holds it: its
    # registration goes through the wrapper in tpk_panel_refresh.c, which keeps
    # the BSP's callbacks and adds the refresh signal. -u pulls the wrapper in
    # even when the BSP is linked before this component.
    target_link_libraries(${COMPONENT_LIB} INTERFACE
        "-Wl,--wrap=esp_lcd_dpi_panel_register_event_callbacks"
        "-Wl,-u,__wrap_esp_lcd_dpi_panel_register_event_callbacks")
endif()
