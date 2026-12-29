# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# A repair of picolibc's stdio, put in at link time for every file that the
# app writes: see src/tpk_picolibc_fix.c. Empty without
# CONFIG_TPK_PICOLIBC_FIX, which newlib does not offer. To check a build:
# fdopen() in the disassembly of application.elf names __wrap___bufio_put.
set(srcs)
if(CONFIG_TPK_PICOLIBC_FIX)
    set(srcs "src/tpk_picolibc_fix.c")
endif()

idf_component_register(SRCS ${srcs})

if(CONFIG_TPK_PICOLIBC_FIX)
    # Nothing calls the function by its name: -u keeps it in the link.
    target_link_libraries(${COMPONENT_LIB} INTERFACE
        "-Wl,--wrap=__bufio_put"
        "-Wl,-u,__wrap___bufio_put")
endif()
