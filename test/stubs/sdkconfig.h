// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
// The Kconfig values of the components under test, at their defaults.
#pragma once
#define CONFIG_LOG_MAXIMUM_LEVEL         3
#define CONFIG_TPK_SDLOG_RING_KB         32
#define CONFIG_TPK_SDLOG_TASK_NAME       "tpk-sdlog"
#define CONFIG_TPK_SDLOG_TASK_CORE       1
#define CONFIG_TPK_SDLOG_TASK_PRIORITY   3
#define CONFIG_TPK_HEARTBEAT_SECONDS       5
#define CONFIG_TPK_HEARTBEAT_TASK_NAME     "tpk-heartbeat"
#define CONFIG_TPK_HEARTBEAT_TASK_STACK    6144
#define CONFIG_TPK_HEARTBEAT_TASK_PRIORITY 2
#define CONFIG_TPK_HEARTBEAT_TASK_CORE     1
#define CONFIG_TPK_PROFILER_TASK_NAME "tpk-profiler"
#define CONFIG_TPK_AUDIO_SAMPLE_RATE   44100
#define CONFIG_TPK_AUDIO_BLOCK_FRAMES  512
#define CONFIG_TPK_AUDIO_TASK_NAME     "tpk-audio"
#define CONFIG_TPK_AUDIO_TASK_STACK    12288
#define CONFIG_TPK_AUDIO_TASK_PRIORITY 10
#define CONFIG_TPK_AUDIO_TASK_CORE     1
