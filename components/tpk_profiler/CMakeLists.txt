# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Tick sampling profiler, from tanmatsu-redalert and tanmatsu-snes.
# GPL-3.0-or-later: an app that links this component is GPL-3.0-or-later.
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
