// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: BSD-2-Clause
//
// The launcher's volume on a PC: which of the two, and what when there is
// none (test/run.sh). The settings are read once in a run of an app, so each
// case is a process of its own.

#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../src/tpk_audio_launcher.c"

static int  speaker, headphones;  // what the launcher kept; -1: nothing
static bool plugged, jack_fails, psram_stack;
static int  opens, open_now;

bool esp_ptr_external_ram(const void* p) {
    (void)p;
    return psram_stack;
}
esp_err_t bsp_input_read_action(bsp_input_action_type_t action, bool* out_state) {
    (void)action;
    if (jack_fails) {
        *out_state = true;  // whatever was there
        return ESP_FAIL;
    }
    *out_state = plugged;
    return ESP_OK;
}
esp_err_t nvs_open(const char* space, nvs_open_mode_t mode, nvs_handle_t* handle) {
    (void)mode;
    opens++;
    if (strcmp(space, "system") != 0 || (speaker < 0 && headphones < 0)) return ESP_ERR_NVS_NOT_FOUND;
    open_now++;
    *handle = 7;
    return ESP_OK;
}
esp_err_t nvs_get_u8(nvs_handle_t handle, const char* key, uint8_t* value) {
    const int kept = strcmp(key, "speaker.volume") == 0 ? speaker : strcmp(key, "hp.volume") == 0 ? headphones : -1;
    if (handle != 7 || kept < 0) return ESP_ERR_NVS_NOT_FOUND;
    *value = (uint8_t)kept;
    return ESP_OK;
}
void nvs_close(nvs_handle_t handle) {
    (void)handle;
    open_now--;
}

static int failures;

// The volume with the plug out, then in, then out again
static void check(const char* what, int kept_speaker, int kept_headphones, bool psram, int want_speaker, int want_headphones) {
    fflush(stdout);
    const pid_t child = fork();
    if (child == 0) {
        speaker = kept_speaker, headphones = kept_headphones, psram_stack = psram;
        const int first  = tpk_audio_launcher_volume();
        plugged          = true;
        psram_stack      = true;  // a later call may come from any task
        const int second = tpk_audio_launcher_volume();
        plugged          = false;
        const int third  = tpk_audio_launcher_volume();
        jack_fails       = true;
        const int fourth = tpk_audio_launcher_volume();
        const bool good  = first == want_speaker && second == want_headphones && third == want_speaker &&
                          fourth == want_speaker && open_now == 0 && opens == (psram ? 0 : 1);
        if (!good) {
            printf("launcher's volume: %s: %d, %d, %d, %d, %d reads: FAILED\n", what, first, second, third, fourth, opens);
        }
        fflush(stdout);
        _exit(good ? 0 : 1);
    }
    int status = 1;
    waitpid(child, &status, 0);
    failures += status != 0;
}

int main(void) {
    check("both", 40, 25, false, 40, 25);
    check("silence is a value", 0, 0, false, 0, 0);
    check("never set", -1, -1, false, TPK_AUDIO_LAUNCHER_DEFAULT, TPK_AUDIO_LAUNCHER_DEFAULT);
    check("only the speaker", 30, -1, false, 30, TPK_AUDIO_LAUNCHER_DEFAULT);
    check("only headphones", -1, 0, false, TPK_AUDIO_LAUNCHER_DEFAULT, 0);
    check("more than there is", 255, 101, false, 100, 100);
    check("a stack in PSRAM", 40, 25, true, TPK_AUDIO_LAUNCHER_DEFAULT, TPK_AUDIO_LAUNCHER_DEFAULT);
    printf("launcher's volume: %s\n", failures == 0 ? "passed" : "FAILED");
    return failures != 0;
}
