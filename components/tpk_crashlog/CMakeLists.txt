# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# Crash record in RTC memory, reported in the next run; stall detector;
# marks and a time limit for the steps of the start.
# MIT: no GPL code in this component.
set(srcs "src/tpk_crashlog.c" "src/tpk_start.c")
if(CONFIG_TPK_START_ENTRY)
    list(APPEND srcs "src/tpk_start_entry.c")
endif()
idf_component_register(
	SRCS
		${srcs}
	INCLUDE_DIRS
		"include"
	PRIV_REQUIRES
		bootloader_support
		esp_app_format
		esp_system
		esp_hw_support
		esp_timer
		log
)

if(CONFIG_TPK_CRASHLOG)
    # Every build, release too: a release build without the wrapper restarts
    # into the app after a crash, and a crash at start-up then loops.
    target_link_libraries(${COMPONENT_LIB} INTERFACE
        "-Wl,--wrap=esp_panic_handler"
        "-Wl,-u,__wrap_esp_panic_handler")
    # The warning of tpk_crashlog_watch() without the trace facility stays a
    # warning: ESP-IDF 6 makes errors of all of them, and a port that built
    # with an older kit must still build.
    target_compile_options(${COMPONENT_LIB} INTERFACE "-Wno-error=attribute-warning")
endif()
if(CONFIG_TPK_START_ENTRY)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,-e,tpk_start_entry" "-Wl,-u,tpk_start_entry")
endif()
