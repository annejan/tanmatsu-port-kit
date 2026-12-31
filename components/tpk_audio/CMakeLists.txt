# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: BSD-2-Clause
#
# The audio output task: pulls blocks from the game's mixer and blocks on the
# I2S write. BSD-2-Clause: no GPL code in this component.
idf_component_register(
	SRCS
		"src/tpk_audio.c"
		"src/tpk_audio_launcher.c"
	INCLUDE_DIRS
		"include"
	PRIV_REQUIRES
		badge-bsp
		esp_driver_i2s
		nvs_flash
)
