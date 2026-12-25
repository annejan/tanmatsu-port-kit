# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# The heartbeat line (frame rate, heap, stack left) in the log, and the same
# as a test record on the SD card for a build without a log.
# MIT: no GPL code in this component.
idf_component_register(
	SRCS
		"src/tpk_heartbeat.c"
	INCLUDE_DIRS
		"include"
	REQUIRES
		freertos
	PRIV_REQUIRES
		esp_app_format
		esp_system
		esp_timer
		heap
		log
)
