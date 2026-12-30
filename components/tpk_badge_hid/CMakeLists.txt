# SPDX-FileCopyrightText: 2025 Badge.Team
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# USB mice, gamepads and keyboards (konsool-HID's badge_hid, as in
# tanmatsu-descent). badge_hid_host.c is Unlicense OR CC0-1.0, the drivers
# are MIT: no GPL code in this component.
idf_component_register(
	SRCS
		"src/badge_hid_host.c"
		"src/badge_hid_drivers.c"
	INCLUDE_DIRS
		"include"
	REQUIRES
		usb
		badge-bsp
		usb_host_hid
		hid-host
	PRIV_REQUIRES
		esp_timer
)

# A game that reads the mouse and the gamepad from badge_hid_take_state()
# turns off their navigation events: a mouse that moves while a button is held
# would otherwise fill the BSP queue and drop the badge's own key releases.
if(CONFIG_TPK_BADGE_HID_NO_NAVIGATION)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE BADGE_HID_NO_NAVIGATION)
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE BADGE_HID_CORE=${CONFIG_TPK_BADGE_HID_CORE})
