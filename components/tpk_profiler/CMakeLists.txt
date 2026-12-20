# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# Tick sampling profiler, from tanmatsu-redalert and tanmatsu-snes.
# MIT: no GPL code in this component.
idf_component_register(
	SRCS
		"src/tpk_profiler.c"
	INCLUDE_DIRS
		"include"
	REQUIRES
		freertos
	PRIV_REQUIRES
		esp_hw_support
		log
)
