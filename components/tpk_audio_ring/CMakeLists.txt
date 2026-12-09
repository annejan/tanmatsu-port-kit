# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The sound ring and the codec-rate measurement, from tanmatsu-snes.
# GPL-3.0-or-later: an app that links this component is GPL-3.0-or-later.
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
