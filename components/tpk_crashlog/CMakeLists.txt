# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Crash record in RTC memory, reported in the next run; stall detector.
# GPL-3.0-or-later: an app that links this component is GPL-3.0-or-later.
idf_component_register(
	SRCS
		"src/tpk_crashlog.c"
	INCLUDE_DIRS
		"include"
	PRIV_REQUIRES
		bootloader_support
		esp_system
		esp_hw_support
		log
)

if(CONFIG_TPK_CRASHLOG)
    # Every build, release too: a release build without the wrapper restarts
    # into the app after a crash, and a crash at start-up then loops.
    target_link_libraries(${COMPONENT_LIB} INTERFACE
        "-Wl,--wrap=esp_panic_handler"
        "-Wl,-u,__wrap_esp_panic_handler")
endif()
