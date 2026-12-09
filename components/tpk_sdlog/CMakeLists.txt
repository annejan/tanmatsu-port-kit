# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: BSD-2-Clause
#
# A copy of the log on the SD card, through a ring buffer and a writer task.
# BSD-2-Clause: no GPL code in this component.
idf_component_register(
	SRCS
		"src/tpk_sdlog.c"
	INCLUDE_DIRS
		"include"
	PRIV_REQUIRES
		log
)
