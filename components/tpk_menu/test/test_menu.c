// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Test of tpk_menu on the PC, through the badge's own input structures
// (script.h). A small app with the rows of a console emulator is played
// three times: by the keys only, by a gamepad only and by a mouse only. Each
// must do the same things. Then the rules one by one.
//   test_menu <scratch folder> [folder for pictures]
#include <ctype.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "mark_three.h"  // made by run.sh with tools/make_mark.py
#include "script.h"
#include "tpk_menu_draw.h"

static int failed;
#define CHECK(what)                                                           \
    do {                                                                      \
        if (!(what)) {                                                        \
            printf("FAILED %s, line %d: %s\n", script_test, __LINE__, #what); \
            failed++;                                                         \
        }                                                                     \
    } while (0)

// ---- A small app ---------------------------------------------------------------

static char card[200];  // the folder that stands for the SD card
static char did_log[2000];
static void did(const char* format, const char* text, int number) {
    const size_t n = strlen(did_log);
    snprintf(did_log + n, sizeof(did_log) - n, format, text, number);
}

static struct {
    int  volume, picture, pad, players, region, drawing, slot;
    char game[400];
} app;
static char volume_text[8];

static const tpk_key_row_t keys[] = {
    {"D-pad", "arrows", "D-pad, left stick"},
    {"A", "A", "left"},
    {"B", "S, left space", "bottom"},
    {"C", "D, other spaces", "right"},
    {"X", "Q", "L1"},
    {"Y", "W", "top"},
    {"Z", "E", "R1"},
    {"Start", "Enter", "Start"},
    {"Mode", "Tab", "Select"},
    {"Menu", "Power, Esc", "Home, Select+Start"},
    {"Save", "F2", NULL},
    {"Load", "F3", NULL},
    {"Picture size", "F4", NULL},
    {"Volume", "volume keys", NULL},
};

static void app_volume(int step) {
    app.volume += 5 * step;
    if (app.volume < 0) app.volume = 0;
    if (app.volume > 100) app.volume = 100;
    snprintf(volume_text, sizeof(volume_text), "%d", app.volume);
    did("volume %s%.0d; ", volume_text, 0);
}

static tpk_menu_config_t config = {
    .machine   = "Mega Drive",
    .picture   = script_picture,
    .show      = script_show,
    .volume    = app_volume,
    .keys      = keys,
    .key_count = sizeof(keys) / sizeof(keys[0]),
};

static const char* const pictures[]  = {"whole pixels", "fill the panel", "television shape"};
static const char* const regions[]   = {"by the game", "America, 60 Hz", "Europe, 50 Hz", "Japan, 60 Hz"};
static const char* const slot_text[] = {"1   27 Dec 14:32", "2   (empty)", "3   26 Dec 21:05", "4   (empty)"};

#define OPTION_ROWS 8
static void option_rows(tpk_row_t* rows) {
    snprintf(volume_text, sizeof(volume_text), "%d", app.volume);
    const tpk_row_t all[OPTION_ROWS] = {
        {.label = "Volume", .value = volume_text, .change = true},
        {.label = "Picture", .value = pictures[app.picture], .change = true},
        {.label = "Pad", .value = app.pad ? "six buttons" : "three buttons", .change = true},
        {.label  = "Players",
         .value  = app.players ? "two" : "one",
         .change = true,
         .help   = "Two: the gamepad is player 1 and the keys are player 2."},
        {.label = "Region", .value = regions[app.region], .change = true},
        {.label = "Drawing", .value = app.drawing ? "fast" : "accurate", .change = true},
        {.label = "Keys"},
        {.label = "Restart"},
    };
    memcpy(rows, all, sizeof(all));
}

// Options. False: the menu closes.
static bool app_options(void) {
    int row = 0;
    for (;;) {
        tpk_row_t rows[OPTION_ROWS];
        option_rows(rows);
        const tpk_did_t d = tpk_menu_list("Options", rows, OPTION_ROWS, &row);
        if (d == TPK_CLOSE) return false;
        if (d == TPK_BACK) return true;
        const int step = d == TPK_LEFT ? -1 : 1;
        switch (row) {
            case 0:
                app_volume(step);
                break;
            case 1:
                app.picture = (app.picture + 3 + step) % 3;
                did("picture %s%.0d; ", pictures[app.picture], 0);
                break;
            case 2:
                app.pad = !app.pad;
                break;
            case 3:
                app.players = !app.players;
                break;
            case 4:
                app.region = (app.region + 4 + step) % 4;
                did("region %s%.0d; ", regions[app.region], 0);
                break;
            case 5:
                app.drawing = !app.drawing;
                break;
            case 6:
                if (tpk_menu_keys() == TPK_CLOSE) return false;
                did("keys%s%.0d; ", "", 0);
                break;
            case 7: {
                const tpk_did_t a = tpk_menu_ask("Restart", "Restart the Mega Drive?",
                                                 "What you did since the last save is lost.", "Yes, restart");
                if (a == TPK_CLOSE) return false;
                did(a == TPK_CHOOSE ? "restart%s%.0d; " : "no restart%s%.0d; ", "", 0);
                if (a == TPK_CHOOSE) return false;
                break;
            }
        }
    }
}

#define MENU_ROWS 6
static void menu_rows(tpk_row_t* rows) {
    const bool      empty          = strstr(slot_text[app.slot], "empty") != NULL;
    const tpk_row_t all[MENU_ROWS] = {
        {.label = "Back to the game"},
        {.label = "Save", .value = slot_text[app.slot], .change = true, .quiet = empty},
        {.label = "Load", .value = slot_text[app.slot], .change = true, .quiet = empty},
        {.label = "Options"},
        {.label = "Other game"},
        {.label = "Leave"},
    };
    memcpy(rows, all, sizeof(all));
}

// The menu of a game that stands still, until it closes
static void app_menu(void) {
    int row = 0;
    for (;;) {
        tpk_row_t rows[MENU_ROWS];
        menu_rows(rows);
        const tpk_did_t d = tpk_menu_list("Copper Canyon", rows, MENU_ROWS, &row);
        if (d == TPK_CLOSE || d == TPK_BACK) {
            did("closed%s%.0d; ", "", 0);
            return;
        }
        if (d == TPK_LEFT || d == TPK_RIGHT) {
            app.slot = (app.slot + 4 + (d == TPK_LEFT ? -1 : 1)) % 4;
            continue;
        }
        switch (row) {
            case 0:
                did("back%s%.0d; ", "", 0);
                return;
            case 1:
                did("save %s%d; ", "", app.slot + 1);
                return;
            case 2:
                did("load %s%d; ", "", app.slot + 1);
                return;
            case 3:
                if (!app_options()) {
                    did("closed%s%.0d; ", "", 0);
                    return;
                }
                break;
            case 4: {
                const tpk_did_t p = tpk_menu_pick(app.game, sizeof(app.game), "md bin gen smd zip sms sg gg");
                if (p == TPK_CHOOSE) {
                    did("game %s%.0d; ", app.game + strlen(card), 0);
                    return;
                }
                if (p == TPK_CLOSE) {
                    did("closed%s%.0d; ", "", 0);
                    return;
                }
                break;
            }
            case 5:
                did("leave%s%.0d; ", "", 0);
                return;
        }
    }
}

static void app_reset(void) {
    memset(&app, 0, sizeof(app));
    app.volume = 60;
    snprintf(app.game, sizeof(app.game), "%s/roms/megadrive/Copper Canyon.md", card);
    did_log[0] = '\0';
}

// ---- The card ------------------------------------------------------------------

static const char* const md_games[] = {
    "Air Garden.md",
    "Bramble Run (Europe).md",
    "Castle of Nine Clocks.bin",
    "Copper Canyon.md",
    "Glass Harbour.md",
    "Hill and Dale (Japan).md",
    "Lantern Keeper.gen",
    "Marmalade Racers.md",
    "Moss.md",
    "Night Ferry.md",
    "Orchard Thief.md",
    "Paper Kites.md",
    "Quiet Engines.md",
    "Rain on Tin.smd",
    "Salt Road.md",
    "Tin Soldier's March.md",
    "Umbrella Season.md",
    "Velvet Underpass.zip",
    "Whale Song.md",
    "Yonder.md",
    "Zinc.md",
    "caf\xC3\xA9 racer.md",
    "notes.txt",
    ".hidden.md",
    "The Extremely Long Journey of a Very Small Snail All the Way Home (Europe) (Rev 2).md",
};

static void make_card(const char* scratch) {
    char path[600];
    snprintf(card, sizeof(card), "%s/sd", scratch);
    snprintf(path, sizeof(path), "rm -rf '%s'", card);
    if (system(path) != 0) exit(1);
    static const char* const folders[] = {"",          "/roms",    "/roms/megadrive", "/roms/megadrive/hacks",
                                          "/roms/sms", "/roms/gg", "/roms/empty",     "/picodrive"};
    for (size_t i = 0; i < sizeof(folders) / sizeof(folders[0]); i++) {
        snprintf(path, sizeof(path), "%s%s", card, folders[i]);
        mkdir(path, 0777);
    }
    for (size_t i = 0; i < sizeof(md_games) / sizeof(md_games[0]); i++) {
        snprintf(path, sizeof(path), "%s/roms/megadrive/%s", card, md_games[i]);
        fclose(fopen(path, "w"));
    }
    static const char* const others[] = {"/roms/sms/Lambo.sms", "/roms/sms/Bruce Lee.sg", "/roms/gg/Wing Warriors.gg",
                                         "/roms/megadrive/hacks/Moss (faster).md"};
    for (size_t i = 0; i < sizeof(others) / sizeof(others[0]); i++) {
        snprintf(path, sizeof(path), "%s%s", card, others[i]);
        fclose(fopen(path, "w"));
    }
    config.root = card;
}

// ---- The mouse finds a row -----------------------------------------------------

// The page that the menu shows now, as far as the place of its rows goes
static tpk_page_t page_of(const tpk_row_t* rows, int count, bool dense, bool head) {
    const tpk_page_t page = {
        .rows = rows, .count = count, .dense = dense, .head = head ? "?" : NULL, .text = head ? "." : NULL};
    return page;
}

// Moves the pointer onto a part of a row that is on the page
static void mouse_row(const tpk_page_t* page, int row, tpk_part_t part) {
    for (int y = 0; y < TPK_MENU_H; y += 2) {
        for (int x = 30; x < TPK_MENU_W - 30; x += 6) {
            tpk_part_t got;
            if (tpk_menu_row_at(page, x, y, &got) == row && got == part) {
                mouse_to(x + 2, y + 6);
                return;
            }
        }
    }
    printf("FAILED %s: row %d is not on the page\n", script_test, row);
    exit(1);
}

// ---- The same things by each device ----------------------------------------------

typedef enum {
    BY_KEYS,
    BY_PAD,
    BY_MOUSE
} by_t;
static const char* const by_name[] = {"keys", "pad", "mouse"};
static by_t              by;
static tpk_page_t        now;  // the page the player is on, for the mouse
static tpk_row_t         now_rows[40];
static int               now_row;  // the chosen row, for the keys and the pad

static void on_menu(void) {
    menu_rows(now_rows);
    now     = page_of(now_rows, MENU_ROWS, false, false);
    now_row = 0;
}
static void on_options(void) {
    option_rows(now_rows);
    now     = page_of(now_rows, OPTION_ROWS, false, false);
    now_row = 0;
}
static void on_question(void) {
    now_rows[0] = (tpk_row_t){.label = "No"};
    now_rows[1] = (tpk_row_t){.label = "Yes"};
    now         = page_of(now_rows, 2, false, true);
    now_row     = 0;
}

static void up(void) {
    if (by == BY_KEYS) key(BSP_INPUT_NAVIGATION_KEY_UP);
    if (by == BY_PAD) pad("u");
}
static void down(void) {
    if (by == BY_KEYS) key(BSP_INPUT_NAVIGATION_KEY_DOWN);
    if (by == BY_PAD) pad("d");
}
// Goes to a row of the page, from the row the player is on
static void go(int row) {
    if (by == BY_MOUSE) {
        mouse_row(&now, row, TPK_PART_ROW);
    }
    for (; now_row < row; now_row++) down();
    for (; now_row > row; now_row--) up();
    now_row = row;
}
static void choose(void) {
    if (by == BY_KEYS) key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    if (by == BY_PAD) pad("a");
    if (by == BY_MOUSE) {
        mouse_row(&now, now_row, TPK_PART_ROW);  // not on its value: a click there changes it
        click(1);
    }
}
static void back(void) {
    if (by == BY_KEYS) key(BSP_INPUT_NAVIGATION_KEY_ESC);
    if (by == BY_PAD) pad("b");
    if (by == BY_MOUSE) click(2);
}
// Left or right on the row the player is on
static void change(int step) {
    if (by == BY_KEYS) key(step < 0 ? BSP_INPUT_NAVIGATION_KEY_LEFT : BSP_INPUT_NAVIGATION_KEY_RIGHT);
    if (by == BY_PAD) pad(step < 0 ? "l" : "r");
    if (by == BY_MOUSE) {
        mouse_row(&now, now_row, step < 0 ? TPK_PART_LESS : TPK_PART_MORE);
        click(1);
    }
}
static void shot_by(const char* name) {
    char full[48];
    snprintf(full, sizeof(full), "%s-%s", name, by_name[by]);
    shot(full);
}

static void play(const char* test, const char* expect) {
    app_menu();
    if (strcmp(did_log, expect) != 0) {
        printf("FAILED %s by %s:\n  did:    %s\n  expect: %s\n", test, by_name[by], did_log, expect);
        failed++;
    }
}

static void begin(const char* test) {
    static char name[80];
    snprintf(name, sizeof(name), "%s by %s", test, by_name[by]);
    tpk_menu_init(&config);  // no list stands anywhere
    script_begin(name);
    wait_ms(30);  // the menu opens: the player needs a moment
    tpk_menu_device(by == BY_KEYS ? TPK_KEYS : by == BY_PAD ? TPK_PAD : TPK_MOUSE);
    app_reset();
    on_menu();
}

static void every_page(void) {
    // Back to the game: the first row is chosen
    begin("back to the game");
    if (by == BY_MOUSE) go(0);
    shot_by("menu");
    choose();
    play("back to the game", "back; ");

    // The menu closes by its own way back too
    begin("back closes");
    back();
    play("back closes", "closed; ");

    // Save in slot 3: two to the right on the row
    begin("save in slot 3");
    go(1);
    shot_by("menu-save");
    change(1);
    menu_rows(now_rows);
    change(1);
    choose();
    play("save in slot 3", "save 3; ");

    // Load from slot 4: one to the left, round the end
    begin("load from slot 4");
    go(2);
    change(-1);
    choose();
    play("load from slot 4", "load 4; ");

    // Options: the volume up, the picture back by one, the region on by two
    begin("options");
    go(3);
    choose();
    on_options();
    if (by == BY_MOUSE) go(0);
    shot_by("options");
    change(1);
    go(1);
    change(-1);
    go(4);
    change(1);
    change(1);
    go(3);
    shot_by("options-help");
    back();
    on_menu();
    now_row = 3;
    go(5);
    choose();
    play("options", "volume 65; picture television shape; region America, 60 Hz; region Europe, 50 Hz; leave; ");
    CHECK(app.volume == 65 && app.picture == 2 && app.region == 2);

    // The keys, and back from them; then Restart: first no, then yes
    begin("keys and restart");
    go(3);
    choose();
    on_options();
    go(6);
    choose();
    shot_by("keys");
    if (by == BY_KEYS) key(BSP_INPUT_NAVIGATION_KEY_DOWN);  // the page moves
    if (by == BY_PAD) pad("d");
    if (by == BY_MOUSE) wheel(-1);
    back();
    go(7);
    choose();
    on_question();
    wait_ms(600);
    if (by == BY_MOUSE) go(0);
    shot_by("question");
    choose();  // "No" is chosen
    on_options();
    now_row = 7;
    if (by == BY_MOUSE) go(7);
    choose();
    on_question();
    wait_ms(600);
    go(1);
    choose();
    play("keys and restart", "keys; no restart; restart; closed; ");

    // Other game: up out of megadrive, into sms, the first file there
    begin("other game");
    go(4);
    choose();
    // megadrive: "..", hacks/, then the games by name; the game that plays is chosen
    wait_ms(20);
    shot_by("files");
    if (by == BY_MOUSE) {
        tpk_row_t  rows[30] = {0};
        tpk_page_t files    = page_of(rows, 25, true, false);
        wheel(1);  // the list goes back to its start
        wheel(1);
        wheel(1);
        wheel(1);
        wheel(1);
        wheel(1);
        mouse_row(&files, 0, TPK_PART_ROW);
        click(1);
        files = page_of(rows, 5, true, false);  // roms: "..", empty/, gg/, megadrive/, sms/
        mouse_row(&files, 4, TPK_PART_ROW);
        click(1);
        files = page_of(rows, 3, true, false);  // sms: "..", Bruce Lee.sg, Lambo.sms
        mouse_row(&files, 2, TPK_PART_ROW);
        click(1);
    } else {
        // The first row by a page back, then ".."
        for (int i = 0; i < 2; i++) {
            if (by == BY_KEYS)
                key(BSP_INPUT_NAVIGATION_KEY_LEFT);
            else
                pad("l");
        }
        choose();
        // roms: megadrive/ is chosen, the folder we came from; sms/ is under it
        down();
        choose();
        // sms: "..", then Bruce Lee.sg and Lambo.sms
        down();
        down();
        choose();
    }
    play("other game", "game /roms/sms/Lambo.sms; ");

    // The file list and back to the menu, then leave
    begin("leave");
    go(4);
    choose();
    back();
    go(5);
    choose();
    play("leave", "leave; ");
}

// ---- The rules, one by one -------------------------------------------------------

static uint32_t picture_sum(void) {
    uint32_t sum = 0;
    for (int i = 0; i < TPK_MENU_W * TPK_MENU_H; i++) {
        sum = sum * 31 + script_shown[i];
    }
    return sum;
}

static void test_rules(void) {
    tpk_row_t rows[MENU_ROWS];
    int       row;
    by = BY_KEYS;

    // Up from the first row is the last row, and down from there the first
    begin("round");
    key(BSP_INPUT_NAVIGATION_KEY_UP);
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    play("round", "leave; ");
    begin("round");
    key(BSP_INPUT_NAVIGATION_KEY_UP);
    key(BSP_INPUT_NAVIGATION_KEY_DOWN);
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    play("round", "back; ");

    // A space bar chooses, Backspace goes back
    begin("space and backspace");
    key(BSP_INPUT_NAVIGATION_KEY_DOWN);
    key(BSP_INPUT_NAVIGATION_KEY_SPACE_M);
    play("space", "save 1; ");
    begin("space and backspace");
    key(BSP_INPUT_NAVIGATION_KEY_BACKSPACE);
    play("backspace", "closed; ");

    // A key that is held comes again after 350 ms, then every 90 ms:
    // 540 ms held is the press and three more (at 350, 440 and 530). A
    // later start or a slower pace gives two.
    begin("repeat");
    nav_event(BSP_INPUT_NAVIGATION_KEY_DOWN, true, 0);
    wait_ms(540);
    nav_event(BSP_INPUT_NAVIGATION_KEY_DOWN, false, 0);
    wait_ms(600);  // let go: nothing more
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    menu_rows(rows);
    row = 0;
    CHECK(tpk_menu_list("Repeat", rows, MENU_ROWS, &row) == TPK_CHOOSE);
    CHECK(row == 4);
    // The same with the pad's stick
    begin("repeat by the stick");
    pad_hold("D");
    wait_ms(540);
    pad_hold("");
    wait_ms(600);
    pad("a");
    row = 0;
    CHECK(tpk_menu_list("Repeat", rows, MENU_ROWS, &row) == TPK_CHOOSE);
    CHECK(row == 4);

    // The power button and Fn+Esc close the menu from every page
    for (int way = 0; way < 2; way++) {
        static const char* const pages[] = {"menu", "options", "keys", "question", "files"};
        for (int p = 0; p < 5; p++) {
            begin(way == 0 ? "power closes" : "Fn+Esc closes");
            if (p == 1 || p == 2 || p == 3) {
                go(3);
                choose();
                on_options();
            }
            if (p == 2) {
                go(6);
                choose();
            }
            if (p == 3) {
                go(7);
                choose();
                wait_ms(600);
            }
            if (p == 4) {
                go(4);
                choose();
            }
            if (way == 0)
                power();
            else
                fn_esc();
            play(pages[p], "closed; ");
        }
    }

    // F1 shows the keys from a list, and Esc there comes back to the list
    begin("F1");
    key(BSP_INPUT_NAVIGATION_KEY_F1);
    wait_ms(20);
    key(BSP_INPUT_NAVIGATION_KEY_ESC);
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    play("F1", "back; ");

    // The volume keys are the volume on every page, and the page shows it
    begin("volume keys");
    go(3);
    choose();
    wait_ms(20);
    nav_event(BSP_INPUT_NAVIGATION_KEY_VOLUME_UP, true, 0);
    nav_event(BSP_INPUT_NAVIGATION_KEY_VOLUME_UP, false, 0);
    wait_ms(20);
    key(BSP_INPUT_NAVIGATION_KEY_ESC);
    nav_event(BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN, true, 0);
    nav_event(BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN, false, 0);
    nav_event(BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN, true, 0);
    nav_event(BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN, false, 0);
    key(BSP_INPUT_NAVIGATION_KEY_ESC);
    play("volume keys", "volume 65; volume 60; volume 55; closed; ");
    {
        tpk_row_t options[OPTION_ROWS];
        app_reset();
        option_rows(options);
        script_begin("the page shows the volume");
        wait_ms(30);
        tpk_menu_list_show("Options", options, OPTION_ROWS, 0);
        const uint32_t before = picture_sum();
        nav_event(BSP_INPUT_NAVIGATION_KEY_VOLUME_UP, true, 0);
        wait_ms(20);
        key(BSP_INPUT_NAVIGATION_KEY_ESC);
        row = 0;
        CHECK(tpk_menu_list("Options", options, OPTION_ROWS, &row) == TPK_BACK);
        CHECK(picture_sum() != before);
    }

    // A question takes no press in its first half second, and a key that is
    // held does not come again in it
    begin("question");
    key(BSP_INPUT_NAVIGATION_KEY_DOWN);
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);  // these two are too early
    wait_ms(520);
    nav_event(BSP_INPUT_NAVIGATION_KEY_DOWN, true, 0);  // to "Yes"
    wait_ms(1000);                                      // held: it stays there
    nav_event(BSP_INPUT_NAVIGATION_KEY_DOWN, false, 0);
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    CHECK(tpk_menu_ask("Restart", "Restart?", "Text", "Yes") == TPK_CHOOSE);
    begin("question: no is chosen");
    wait_ms(520);
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    CHECK(tpk_menu_ask("Restart", "Restart?", "Text", "Yes") == TPK_BACK);
    begin("an error has one row");
    wait_ms(520);
    shot("error-keys");
    key(BSP_INPUT_NAVIGATION_KEY_DOWN);
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    CHECK(tpk_menu_ask("Sega CD", "The BIOS is missing", "Put it on the card as /sd/picodrive/bios_CD_E.bin", NULL) ==
          TPK_BACK);

    // A button that is down when the menu opens is not a press
    script_begin("a button held at the start");
    tpk_menu_device(TPK_PAD);
    script_usb.pad = true;
    memset(&script_usb.report, 0, sizeof(script_usb.report));
    script_usb.report.valid = true;
    script_usb.report.lx = script_usb.report.ly = 128;
    script_usb.report.buttons.a                 = 1;
    wait_ms(300);
    pad_hold("");
    pad("d");
    pad("a");
    menu_rows(rows);
    row = 0;
    CHECK(tpk_menu_list("Held", rows, MENU_ROWS, &row) == TPK_CHOOSE);
    CHECK(row == 1);

    // Select with Start closes and chooses nothing; Home closes
    begin("the pad closes");
    pad_hold("e");
    pad_hold("es");
    play("select and start", "closed; ");
    begin("the pad closes");
    pad("h");
    play("home", "closed; ");
    // A pad that is pulled out lets go of what it held
    begin("pad out");
    pad_hold("d");
    pad_out();
    wait_ms(1000);
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    play("pad out", "save 1; ");

    // The mouse: "<" and the value itself change a value, the label chooses
    {
        script_begin("mouse on a value");
        wait_ms(30);
        menu_rows(rows);
        const tpk_page_t page = page_of(rows, MENU_ROWS, false, false);
        mouse_row(&page, 1, TPK_PART_LESS);
        click(1);
        row = 0;
        CHECK(tpk_menu_list("Mouse", rows, MENU_ROWS, &row) == TPK_LEFT && row == 1);
        mouse_row(&page, 2, TPK_PART_MORE);
        click(1);
        CHECK(tpk_menu_list("Mouse", rows, MENU_ROWS, &row) == TPK_RIGHT && row == 2);
        mouse_row(&page, 2, TPK_PART_ROW);
        click(1);
        CHECK(tpk_menu_list("Mouse", rows, MENU_ROWS, &row) == TPK_CHOOSE && row == 2);
        // A click beside the rows does nothing; the right button goes back
        mouse_to(400, 20);
        click(1);
        mouse_to(400, 400);
        click(1);
        click(2);
        CHECK(tpk_menu_list("Mouse", rows, MENU_ROWS, &row) == TPK_BACK && row == 2);
        // The wheel moves the chosen row and stops at the ends
        wheel(-1);
        wheel(-1);
        wheel(-1);
        wheel(-1);
        wheel(-1);
        wheel(1);
        key(BSP_INPUT_NAVIGATION_KEY_RETURN);
        CHECK(tpk_menu_list("Mouse", rows, MENU_ROWS, &row) == TPK_CHOOSE && row == 4);
    }

    // Files: only the endings that were asked for, no hidden files, folders
    // first, then by name without regard to capitals; a letter jumps
    {
        char path[400];
        script_begin("files");
        wait_ms(30);
        snprintf(path, sizeof(path), "%s/roms/megadrive", card);
        key(BSP_INPUT_NAVIGATION_KEY_HOME);  // the list stands where it was left: to its start
        key(BSP_INPUT_NAVIGATION_KEY_DOWN);  // from ".." to hacks/
        key(BSP_INPUT_NAVIGATION_KEY_DOWN);  // Air Garden
        key(BSP_INPUT_NAVIGATION_KEY_DOWN);  // Bramble Run
        key(BSP_INPUT_NAVIGATION_KEY_DOWN);  // café racer: before Castle
        key(BSP_INPUT_NAVIGATION_KEY_RETURN);
        CHECK(tpk_menu_pick(path, sizeof(path), "md bin gen smd zip") == TPK_CHOOSE);
        CHECK(strcmp(path + strlen(card), "/roms/megadrive/caf\xC3\xA9 racer.md") == 0);
        // It begins at the file it is given; "m" twice is the second name with an M
        letter('m');
        letter('M');
        key(BSP_INPUT_NAVIGATION_KEY_RETURN);
        CHECK(tpk_menu_pick(path, sizeof(path), "md bin gen smd zip") == TPK_CHOOSE);
        CHECK(strcmp(path + strlen(card), "/roms/megadrive/Moss.md") == 0);
        // The last row is the last name; one more down is ".." again
        key(BSP_INPUT_NAVIGATION_KEY_END);
        key(BSP_INPUT_NAVIGATION_KEY_RETURN);
        CHECK(tpk_menu_pick(path, sizeof(path), "md bin gen smd zip") == TPK_CHOOSE);
        CHECK(strcmp(path + strlen(card), "/roms/megadrive/Zinc.md") == 0);
        // The long name is in the list, and nothing of it is drawn past the edge
        letter('t');
        wait_ms(20);
        shot("files-long-name");
        key(BSP_INPUT_NAVIGATION_KEY_RETURN);
        CHECK(tpk_menu_pick(path, sizeof(path), "md bin gen smd zip") == TPK_CHOOSE);
        CHECK(strstr(path, "Snail All the Way Home (Europe) (Rev 2).md") != NULL);
        // A file that is gone: its folder. A folder that is gone: the one above.
        snprintf(path, sizeof(path), "%s/roms/sms/gone.sms", card);
        key(BSP_INPUT_NAVIGATION_KEY_DOWN);
        key(BSP_INPUT_NAVIGATION_KEY_RETURN);
        CHECK(tpk_menu_pick(path, sizeof(path), "sms sg") == TPK_CHOOSE);
        CHECK(strcmp(path + strlen(card), "/roms/sms/Bruce Lee.sg") == 0);
        snprintf(path, sizeof(path), "%s/roms/gone/deeper/x.md", card);
        key(BSP_INPUT_NAVIGATION_KEY_ESC);
        CHECK(tpk_menu_pick(path, sizeof(path), "md") == TPK_BACK);
        // Nothing above the card: its first row is a folder, not ".."
        snprintf(path, sizeof(path), "/");
        key(BSP_INPUT_NAVIGATION_KEY_RETURN);  // picodrive/, which has no games
        wait_ms(20);
        shot("files-empty");
        key(BSP_INPUT_NAVIGATION_KEY_RETURN);  // "..": back on the card
        key(BSP_INPUT_NAVIGATION_KEY_DOWN);    // roms/
        key(BSP_INPUT_NAVIGATION_KEY_RETURN);
        key(BSP_INPUT_NAVIGATION_KEY_DOWN);  // "..", empty/, gg/
        key(BSP_INPUT_NAVIGATION_KEY_DOWN);
        key(BSP_INPUT_NAVIGATION_KEY_RETURN);
        key(BSP_INPUT_NAVIGATION_KEY_DOWN);
        key(BSP_INPUT_NAVIGATION_KEY_RETURN);
        CHECK(tpk_menu_pick(path, sizeof(path), "md bin gen smd zip sms sg gg") == TPK_CHOOSE);
        CHECK(strcmp(path + strlen(card), "/roms/gg/Wing Warriors.gg") == 0);
    }

    // A note stands at the bottom until the player does something
    {
        script_begin("note");
        wait_ms(30);
        menu_rows(rows);
        tpk_menu_note("The card is full", true);
        tpk_menu_list_show("Note", rows, MENU_ROWS, 1);
        const uint32_t with = picture_sum();
        shot("note");
        key(BSP_INPUT_NAVIGATION_KEY_DOWN);
        key(BSP_INPUT_NAVIGATION_KEY_UP);
        wait_ms(20);
        key(BSP_INPUT_NAVIGATION_KEY_RETURN);
        row = 1;
        CHECK(tpk_menu_list("Note", rows, MENU_ROWS, &row) == TPK_CHOOSE && row == 1);
        CHECK(picture_sum() != with);
    }

    // A list that is longer than the page, and a list under one of its
    // rows: back from that one, the long list stands as it was, not moved
    // to fit its chosen row anew
    {
        static tpk_row_t options[20], under[3];
        static char      labels[20][24];
        for (int i = 0; i < 20; i++) {
            snprintf(labels[i], sizeof(labels[i]), "Option %d", i + 1);
            options[i].label = labels[i];
        }
        under[0].label = under[1].label = under[2].label = "A name";
        const tpk_page_t model = {.rows = options, .count = 20};
        const int        fit   = tpk_menu_rows_fit(&model);
        tpk_menu_init(&config);
        script_begin("a list under a long list");
        wait_ms(30);
        for (int i = 0; i < 15; i++) key(BSP_INPUT_NAVIGATION_KEY_DOWN);  // the list moves
        for (int i = 0; i < 3; i++) key(BSP_INPUT_NAVIGATION_KEY_UP);     // and stays where it is
        key(BSP_INPUT_NAVIGATION_KEY_RETURN);
        row = 0;
        CHECK(tpk_menu_list("Options", options, 20, &row) == TPK_CHOOSE && row == 12);
        script_begin("a list under a long list: under it");
        wait_ms(30);
        key(BSP_INPUT_NAVIGATION_KEY_ESC);
        int under_row = 0;
        CHECK(tpk_menu_list("Names", under, 3, &under_row) == TPK_BACK);
        // A click on the first row of the page says where the list stands
        script_begin("a list under a long list: back");
        wait_ms(30);
        mouse_to(400, 20);
        mouse_row(&model, 0, TPK_PART_ROW);
        shot("list-under-list");
        click(1);
        CHECK(tpk_menu_list("Options", options, 20, &row) == TPK_CHOOSE);
        CHECK(row == 15 - fit + 1 + 2);  // row 16 was two rows before the edge
        if (row != 15 - fit + 1 + 2) printf("  the list stands at row %d\n", row);
    }

    // A click on the value of the last row that shows changes it, and the
    // app shows the list again: it does not move to give that row two rows
    // of context, so a second click in the same place is the same row
    {
        static tpk_row_t options[20];
        for (int i = 0; i < 20; i++) {
            options[i] = (tpk_row_t){.label = "An option", .value = "off", .change = true};
        }
        const tpk_page_t model = {.rows = options, .count = 20};
        const int        fit   = tpk_menu_rows_fit(&model);
        tpk_menu_init(&config);
        script_begin("a click at the edge of a list");
        wait_ms(30);
        mouse_to(400, 20);
        mouse_row(&model, fit - 1, TPK_PART_MORE);
        click(1);
        row = 0;
        CHECK(tpk_menu_list("Clicks", options, 20, &row) == TPK_RIGHT && row == fit - 1);
        options[row].value = "on";
        script_begin("a click at the edge of a list: again");
        wait_ms(30);
        click(1);
        CHECK(tpk_menu_list("Clicks", options, 20, &row) == TPK_RIGHT && row == fit - 1);
        if (row != fit - 1) printf("  the second click was on row %d, the first on %d\n", row, fit - 1);
    }

    // A click with no pointer on the screen chooses nothing: it shows the
    // pointer, and the row under it. (The mouse's wheel click opened the
    // menu and the player clicks again: the pointer's place from the time
    // before is on a row, and in an app that row can be "Leave".)
    {
        tpk_row_t        rows[6];
        static char      labels[6][24];
        for (int i = 0; i < 6; i++) {
            snprintf(labels[i], sizeof(labels[i]), "Row %d", i);
            rows[i] = (tpk_row_t){.label = labels[i]};
        }
        const tpk_page_t model = {.rows = rows, .count = 6};
        tpk_menu_init(&config);
        script_begin("a click with no pointer");
        wait_ms(30);
        mouse_row(&model, 4, TPK_PART_ROW);    // the pointer shows, on the fifth row
        key(BSP_INPUT_NAVIGATION_KEY_UP);      // the keys: the pointer is gone
        wait_ms(30);
        click(1);                              // nobody sees where: it only shows the pointer
        wait_ms(30);
        click(1);                              // now it is a choice
        row = 0;
        CHECK(tpk_menu_list("Blind", rows, 6, &row) == TPK_CHOOSE && row == 4);
    }

    // A pad's button that is down since the game is no press, also when a
    // key waits in the queue at the menu's first look. (The look ended at
    // the key, before the pad was read: the next look took Home for new.)
    {
        tpk_row_t rows[3] = {{.label = "One"}, {.label = "Two"}, {.label = "Xylophone"}};
        tpk_menu_init(&config);
        script_begin("a button held from the game, and a key");
        script_usb.pad                 = true;
        script_usb.report.valid        = true;
        script_usb.report.lx = script_usb.report.ly = script_usb.report.rx = script_usb.report.ry = 128;
        script_usb.report.buttons.home = 1;  // held, and no step of the script: it was down before
        letter('x');
        wait_ms(100);
        key(BSP_INPUT_NAVIGATION_KEY_ESC);
        row = 0;
        CHECK(tpk_menu_list("Held", rows, 3, &row) == TPK_BACK && row == 2);
        memset(&script_usb, 0, sizeof(script_usb));
    }
    script_begin("end");
}

// ---- A machine's own colour and mark -----------------------------------------------

// The pixels of a colour in the picture that shows, from row y0 up to y1
static int pixels_of(uint32_t rgb, int y0, int y1) {
    const uint16_t c = (uint16_t)((rgb >> 8 & 0xF800) | (rgb >> 5 & 0x07E0) | (rgb >> 3 & 0x001F));
    int            n = 0;
    for (int i = y0 * TPK_MENU_W; i < y1 * TPK_MENU_W; i++) {
        n += script_shown[i] == c;
    }
    return n;
}

static void test_touch(void) {
    enum {
        BLUE = 0x5A8DEE,
        GOLD = 0xD6BC5A,
        TOP  = 56
    };
    tpk_row_t rows[OPTION_ROWS];
    option_rows(rows);
    tpk_menu_init(&config);
    script_begin("touch");
    // Without one: the common blue, in the chosen row's bar and the values, and no mark
    tpk_menu_list_show("Options", rows, OPTION_ROWS, 1);
    CHECK(pixels_of(BLUE, TOP, TPK_MENU_H) > 136 && pixels_of(BLUE, 0, TOP) == 0);
    CHECK(pixels_of(GOLD, 0, TPK_MENU_H) == 0);
    // A mark alone is in the common blue: three discs of some 30 pixels each
    config.mark = mark_three;
    tpk_menu_list_show("Options", rows, OPTION_ROWS, 1);
    const int blue_mark = pixels_of(BLUE, 0, TOP);
    CHECK(blue_mark > 60 && blue_mark < 120);
    // With a colour of its own: no blue is left, and the mark has the colour
    config.accent   = GOLD;
    const int blues = pixels_of(BLUE, TOP, TPK_MENU_H);
    tpk_menu_list_show("Options", rows, OPTION_ROWS, 1);
    script_save("touch-gold");
    CHECK(pixels_of(BLUE, 0, TPK_MENU_H) == 0);
    CHECK(pixels_of(GOLD, TOP, TPK_MENU_H) == blues);
    CHECK(pixels_of(GOLD, 0, TOP) == blue_mark);
    // The scrollbar of a list too
    static tpk_row_t list[40];
    for (int i = 0; i < 40; i++) list[i].label = "A row";
    tpk_menu_list_show("List", list, 40, 5);
    CHECK(pixels_of(BLUE, 0, TPK_MENU_H) == 0);
    CHECK(pixels_of(GOLD, TOP, TPK_MENU_H) > 136 + 4 * 16);  // the chosen row's bar, and the scrollbar's thumb
    // And back
    config.accent = 0;
    config.mark   = NULL;
    tpk_menu_list_show("Options", rows, OPTION_ROWS, 1);
    CHECK(pixels_of(GOLD, 0, TPK_MENU_H) == 0 && pixels_of(BLUE, 0, TOP) == 0);
    CHECK(pixels_of(BLUE, TOP, TPK_MENU_H) == blues);
    // The app may change it while the menu shows: the pictures that hold
    // the page in the old colour are drawn anew (the build compares each
    // picture with the whole page)
    script_begin("touch: changed while the menu shows");
    wait_ms(30);
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    int row = 1;
    CHECK(tpk_menu_list("Options", rows, OPTION_ROWS, &row) == TPK_CHOOSE);
    config.accent = GOLD;
    config.mark   = mark_three;
    for (int i = 0; i < 2; i++) {
        CHECK(tpk_menu_list("Options", rows, OPTION_ROWS, &row) == TPK_CHOOSE);
        CHECK(pixels_of(BLUE, 0, TPK_MENU_H) == 0 && pixels_of(GOLD, 0, TOP) == blue_mark);
    }
    config.accent = 0;
    config.mark   = NULL;
    script_begin("end");
}

// ---- What cannot be -----------------------------------------------------------------

static int  reds;  // pixels in the colour for errors in the bottom bar, at the script's mark
static void take_reds(int number) {
    (void)number;
    reds = pixels_of(0xE5484D, TPK_MENU_H - 40, TPK_MENU_H);
}

static void test_edges(void) {
    char path[400];
    tpk_menu_init(&config);
    // No rows: back at once, without a look at the input
    script_begin("no rows");
    int row = 0;
    CHECK(tpk_menu_list("Empty", NULL, 0, &row) == TPK_BACK);
    // A file whose path does not fit what the app gave: it is not chosen,
    // and the page says why
    script_begin("a name too long");
    script_mark = take_reds;
    wait_ms(30);
    key(BSP_INPUT_NAVIGATION_KEY_DOWN);  // from "..": the one file there
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    shot("name-too-long");
    mark(0);
    key(BSP_INPUT_NAVIGATION_KEY_ESC);
    snprintf(path, sizeof(path), "%s/roms/megadrive/hacks", card);
    const size_t fits = strlen(path) + 4;  // the folder fits, the file in it does not
    CHECK(tpk_menu_pick(path, fits, "md") == TPK_BACK);
    CHECK(strlen(path) + 4 == fits);  // the path is as it was
    CHECK(reds > 100);                // and the page said so, in the colour for errors
    script_mark = NULL;
    script_begin("end");
}

// ---- A long list -----------------------------------------------------------------

#define MANY 500
static char many[MANY][24];
static int  by_text(const void* a, const void* b) {
    const int c = strcasecmp(a, b);
    return c != 0 ? c : strcmp(a, b);
}
static unsigned long marks[8];
static void          take_mark(int number) {
    marks[number] = tpk_menu_pixels;
}

static void test_long_list(void) {
    char                     path[400], folder[300];
    // 500 names: five that start with a digit, the others spread over the letters
    static const char* const digits[] = {"1 on 1.md", "2 Fast.md", "3 Ninjas.md", "7 Up.md", "9 Lives.md"};
    snprintf(folder, sizeof(folder), "%s/roms/many", card);
    mkdir(folder, 0777);
    for (int i = 0; i < MANY; i++) {
        if (i < 5)
            snprintf(many[i], sizeof(many[i]), "%s", digits[i]);
        else
            snprintf(many[i], sizeof(many[i]), "%c%s %03d.md", 'A' + i * 7 % 26, i % 3 ? "ame" : "ALLEY", i);
        snprintf(path, sizeof(path), "%s/%s", folder, many[i]);
        fclose(fopen(path, "w"));
    }
    qsort(many, MANY, sizeof(many[0]), by_text);
    static tpk_row_t rows[MANY + 1];  // only their number counts, for the place of a row on the page
    const tpk_page_t list = page_of(rows, MANY + 1, true, false);
    const int        fit  = tpk_menu_rows_fit(&list);
    script_mark           = take_mark;
    tpk_menu_init(&config);
#define PICKED(name) \
    (tpk_menu_pick(path, sizeof(path), "md") == TPK_CHOOSE && strcmp(strrchr(path, '/') + 1, name) == 0)

    // A key that is held: the press, again after 350 ms and every 90 ms up
    // to 1.2 seconds (10 times, the last at 1160 ms), then every 35 ms from
    // 1250 ms on: 50 times before the key is let go at 3 seconds. That is 61
    // rows, and 35 ms holds as a pace though the menu looks every 10 ms.
    // Let go: it stops at once.
    script_begin("500 names: a held key");
    wait_ms(30);
    nav_event(BSP_INPUT_NAVIGATION_KEY_DOWN, true, 0);
    wait_ms(3000);
    nav_event(BSP_INPUT_NAVIGATION_KEY_DOWN, false, 0);
    wait_ms(1000);
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    snprintf(path, sizeof(path), "%s", folder);
    CHECK(PICKED(many[60]));  // row 0 is ".."
    // The same by the pad's D-pad, from where the list stands: 61 more
    script_begin("500 names: a held D-pad");
    wait_ms(30);
    pad_hold("d");
    wait_ms(3000);
    pad_hold("");
    wait_ms(1000);
    pad("a");
    CHECK(PICKED(many[60 + 61]));
    // Held, it stops at the end of the list; a new press goes round
    script_begin("500 names: the end");
    wait_ms(30);
    key(BSP_INPUT_NAVIGATION_KEY_HOME);
    key(BSP_INPUT_NAVIGATION_KEY_DOWN);
    key(BSP_INPUT_NAVIGATION_KEY_DOWN);
    key(BSP_INPUT_NAVIGATION_KEY_DOWN);
    nav_event(BSP_INPUT_NAVIGATION_KEY_UP, true, 0);
    wait_ms(2000);
    nav_event(BSP_INPUT_NAVIGATION_KEY_UP, false, 0);
    key(BSP_INPUT_NAVIGATION_KEY_DOWN);  // from "..": the first name
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    CHECK(PICKED(many[0]));
    script_begin("500 names: round");
    wait_ms(30);
    key(BSP_INPUT_NAVIGATION_KEY_HOME);
    key(BSP_INPUT_NAVIGATION_KEY_UP);
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    CHECK(PICKED(many[MANY - 1]));

    // Left and Right are a page, less one row to keep one's place
    script_begin("500 names: pages");
    wait_ms(30);
    key(BSP_INPUT_NAVIGATION_KEY_HOME);
    key(BSP_INPUT_NAVIGATION_KEY_RIGHT);
    key(BSP_INPUT_NAVIGATION_KEY_RIGHT);
    key(BSP_INPUT_NAVIGATION_KEY_RIGHT);
    key(BSP_INPUT_NAVIGATION_KEY_LEFT);
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    CHECK(PICKED(many[2 * (fit - 1) - 1]));
    script_begin("500 names: pages by the pad");
    wait_ms(30);
    pad("r");
    pad("a");
    CHECK(PICKED(many[3 * (fit - 1) - 1]));

    // A digit and a letter jump to the next name that starts with it
    script_begin("500 names: a digit, a letter");
    wait_ms(30);
    letter('7');
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    CHECK(PICKED("7 Up.md"));
    letter('q');
    letter('Q');
    key(BSP_INPUT_NAVIGATION_KEY_RETURN);
    {
        int q = 0;
        while (tolower((unsigned char)many[q][0]) != 'q') q++;
        CHECK(PICKED(many[q + 1]));
    }

    // Two rows stay in sight past the chosen one. Down to row 20: the page
    // then starts at row 20 - fit + 3, and a click on its last row says so.
    for (int way = 0; way < 3; way++) {
        script_begin(way == 0   ? "500 names: context by keys"
                     : way == 1 ? "500 names: context by the pad"
                                : "500 names: context by the wheel");
        wait_ms(30);
        key(BSP_INPUT_NAVIGATION_KEY_HOME);
        for (int i = 0; i < 20; i++) {
            if (way == 0) key(BSP_INPUT_NAVIGATION_KEY_DOWN);
            if (way == 1) pad("d");
            if (way == 2) wheel(-1);
        }
        mouse_row(&list, fit - 1, TPK_PART_ROW);
        click(1);
        CHECK(PICKED(many[20 + 2 - 1]));
        // And up again: nine rows up is row 11, the page starts two rows before it
        key(BSP_INPUT_NAVIGATION_KEY_HOME);
        for (int i = 0; i < 20; i++) key(BSP_INPUT_NAVIGATION_KEY_DOWN);
        for (int i = 0; i < 9; i++) {
            if (way == 0) key(BSP_INPUT_NAVIGATION_KEY_UP);
            if (way == 1) pad("u");
            if (way == 2) wheel(1);
        }
        mouse_to(400, 20);  // off the rows first: a click needs a move onto the row
        mouse_row(&list, 0, TPK_PART_ROW);
        click(1);
        CHECK(PICKED(many[11 - 2 - 1]));
    }

    // The list stands where it was when the player comes back
    script_begin("500 names: back and again");
    wait_ms(30);
    key(BSP_INPUT_NAVIGATION_KEY_HOME);
    for (int i = 0; i < 5; i++) key(BSP_INPUT_NAVIGATION_KEY_RIGHT);
    key(BSP_INPUT_NAVIGATION_KEY_ESC);
    snprintf(path, sizeof(path), "%s", folder);
    CHECK(tpk_menu_pick(path, sizeof(path), "md") == TPK_BACK);
    mouse_to(400, 20);
    // A page moves the list with the chosen row: from the top that row
    // stays the third on the page, with two rows in sight before it
    mouse_row(&list, 2, TPK_PART_ROW);
    click(1);
    CHECK(PICKED(many[5 * (fit - 1) - 1]));

    // What a step draws. The pictures take turns, so each holds the page of
    // two steps before: a step in the page is two rows, one at the edge is
    // every row, and neither is the two bars.
    script_begin("500 names: what a step draws");
    wait_ms(30);
    key(BSP_INPUT_NAVIGATION_KEY_ESC);
    snprintf(path, sizeof(path), "%s/roms", card);  // another place first: the list is drawn whole after it
    CHECK(tpk_menu_pick(path, sizeof(path), "md") == TPK_BACK);
    snprintf(path, sizeof(path), "%s", folder);
    const unsigned long before = tpk_menu_pixels;
    script_begin("500 names: what a step draws");
    wait_ms(30);
    mark(4);
    key(BSP_INPUT_NAVIGATION_KEY_HOME);
    key(BSP_INPUT_NAVIGATION_KEY_DOWN);
    key(BSP_INPUT_NAVIGATION_KEY_DOWN);
    key(BSP_INPUT_NAVIGATION_KEY_DOWN);
    mark(0);
    key(BSP_INPUT_NAVIGATION_KEY_DOWN);
    mark(1);
    for (int i = 4; i < fit - 3; i++) key(BSP_INPUT_NAVIGATION_KEY_DOWN);  // to the last row before the list moves
    mark(2);
    key(BSP_INPUT_NAVIGATION_KEY_DOWN);
    mark(3);
    key(BSP_INPUT_NAVIGATION_KEY_ESC);
    CHECK(tpk_menu_pick(path, sizeof(path), "md") == TPK_BACK);
    const unsigned long whole = marks[4] - before, step = marks[1] - marks[0], edge = marks[3] - marks[2];
    printf(
        "a list of %d names, %d on a page: the whole page is %lu pixels, a step in the page %lu, a step at the edge "
        "%lu\n",
        MANY, fit, whole, step, edge);
    CHECK(whole > 384000);
    CHECK(step < whole / 6);
    CHECK(edge < whole);
    script_begin("end");
}

int main(int argc, char** argv) {
    if (argc < 2) {
        printf("test_menu <scratch folder> [folder for pictures]\n");
        return 2;
    }
    script_shots = argc > 2 ? argv[2] : NULL;
    make_card(argv[1]);
    tpk_menu_init(&config);
    for (by = BY_KEYS; by <= BY_MOUSE; by++) {
        every_page();
    }
    test_rules();
    test_touch();
    test_edges();
    test_long_list();
    if (failed != 0) {
        printf("%d check(s) FAILED\n", failed);
        return 1;
    }
    printf("menu: every page by keys, by pad and by mouse, and the rules: ok (%d pictures drawn)\n", script_shows);
    return 0;
}
