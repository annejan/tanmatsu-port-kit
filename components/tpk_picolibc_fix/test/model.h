// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#pragma once
#include "stdio-bufio.h"
extern char   card[4096];
extern size_t card_len, card_room;
void          small_fwrite(const char* from, int bytes, struct __file_bufio* bf);
