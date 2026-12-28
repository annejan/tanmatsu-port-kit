# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# The software rasteriser, from tanmatsu-descent3.
# MIT: no GPL code in this component.
idf_component_register(
	SRCS
		"src/tpk_raster.cpp"
	INCLUDE_DIRS
		"include"
)
# Its prices were made with these. A debug build must not draw with -Og. A game that is built with
# -ftrivial-auto-var-init=zero keeps that: the arrays that cost time are marked in the source.
target_compile_options(${COMPONENT_LIB} PRIVATE
	-O3
	-fsingle-precision-constant
	-fno-math-errno
	-fno-exceptions
	-fno-rtti
	-fno-threadsafe-statics
)
