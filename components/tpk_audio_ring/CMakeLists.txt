# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# The sound ring and the codec-rate measurement, from tanmatsu-snes.
# MIT: no GPL code in this component.
idf_component_register(
	SRCS
		"src/tpk_audio_ring.c"
	INCLUDE_DIRS
		"include"
	REQUIRES
		tpk_audio
	PRIV_REQUIRES
		esp_timer
)
