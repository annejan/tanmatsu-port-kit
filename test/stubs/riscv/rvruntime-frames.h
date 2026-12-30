// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The registers of a task that waits, in the size and order of the RISC-V
// header: 37 words, the program counter and the return address first.
#pragma once
#include <stdint.h>
typedef struct {
    uint32_t mepc, ra, sp, others[31], mcause, mtval, mhartid;
} RvExcFrame;
