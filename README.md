# tanmatsu-port-kit

The platform pieces that every Tanmatsu game or emulator port copied by
hand, as ESP-IDF components. A port pins this repository and uses the
components. It does not copy the files.

Each piece here is the best published copy, as the `port-game` skill
([`references/scaffold.md`](https://github.com/annejan/tanmatsu-skills/blob/master/skills/port-game/references/scaffold.md),
"Best copy of each shared piece") names it. The
fixes that other ports made later are added. Before this kit, seven ports
held seven copies of each piece, each copy in a different state.

The skills that explain why each piece is the way it is are in
[annejan/tanmatsu-skills](https://github.com/annejan/tanmatsu-skills): the
[`tanmatsu`](https://github.com/annejan/tanmatsu-skills/tree/master/skills/tanmatsu)
skill for the platform (including `scripts/p4port.sh` and
`scripts/p4console.py`, which `port-kit.mk` points to for the P4's console)
and the
[`port-game`](https://github.com/annejan/tanmatsu-skills/tree/master/skills/port-game)
skill for ports. Where this README names `display.md` or `diagnostics.md`,
those are files in `port-game/references/`.

## Components and licences

Every component is under a permissive licence: MIT or BSD-2-Clause, with
one file under Unlicense OR CC0-1.0 and one font table under OFL-1.1 AND MIT. A port under any licence can use them
all, also a port whose engine has no licence or a non-free one.

| Component | What it does | Licence |
|---|---|---|
| `tpk_badge_hid` | USB mice, gamepads and keyboards, with presses latched and the pad's buttons named by its numbering | `badge_hid_host.*`: Unlicense OR CC0-1.0. `badge_hid_drivers.*`, build files: MIT |
| `tpk_display` | Present task: the PPA scales and rotates into the panel's two DPI framebuffers. The flip waits for the refresh signal. An input stride, a mailbox where the newest picture wins, and a size for each picture. A dump of the picture to the card; `tools/shot2png.py` makes a PNG of it | MIT |
| `tpk_audio` | Audio output task that pulls blocks from the game's mixer | BSD-2-Clause |
| `tpk_sdlog` | Log to the SD card through a ring buffer and a writer task, with an fsync timer | BSD-2-Clause |
| `tpk_audio_ring` | Ring between a game that makes sound each frame and the codec, with the codec-rate measurement | MIT |
| `tpk_crashlog` | Two-run crash report that survives a second fault, stall detector with the deep stack scan and a start after it that goes to the launcher, reset-reason check. Named steps of the start with a time limit each, a report in a file for a build without a log, and an entry point that clears the flash cache | MIT |
| `tpk_heartbeat` | Heartbeat line: frame rate, heap, and the stack each named task has left. The same line as a test record on the card, for a build without a log | MIT |
| `tpk_profiler` | Sampling profiler, 100 samples a second; `tools/profile_report.py` makes the report | MIT |
| `tpk_menu` | One menu for the emulators: rows, options, a file list, a question, an error, a page with the keys. By keyboard, by gamepad and by mouse; the power button closes it. A test on the PC plays it through the BSP's own events | MIT. `src/tpk_menu_font.c` (the letters of Saira Regular as pax-gfx has them): OFL-1.1 AND MIT. `src/tpk_menu_icon.h` (the launcher's sign of the F1 key): MIT, Nicolai Electronics |
| `tpk_raster` | Software rasteriser for 3D games: textured polygons with perspective, mip levels, light, lightmaps, a depth buffer, holes, blending and addition, in bands of lines that both cores take in turn. Uses the P4's vector instructions. In this form it has not run on the badge yet | MIT |
| `tpk_picolibc_fix` | A repair of picolibc's stdio, off by default (`TPK_PICOLIBC_FIX`): `fwrite()` that fills a file's buffer exactly, then `fputc()` or `fprintf()`, wrote one byte behind the buffer | MIT |
| `port-kit.mk` | Make targets: badgelink, install, install-metadata, install-sd, run. Refuses flash, flashmonitor and erase for `DEVICE=tanmatsu`; `make monitor P4PORT=<P4 tty>` reads the console without a reset | CC0-1.0 |
| `examples/minimal` | An app that uses every component, with tests that run from a trigger file | `main.c` and build files: CC0-1.0 |

`tpk_audio_ring`, `tpk_crashlog`, `tpk_profiler` and
`tools/profile_report.py` were GPL-3.0-or-later until 2026-12-20, because
they came from ports of GPL engines (tanmatsu-snes, tanmatsu-scummvm,
tanmatsu-descent, tanmatsu-redalert). Their author is their only copyright
holder and put them under MIT here. Checked before the change: one author
in the history of each file in those ports, and none of their code lines
is in an engine's source. The copies in those ports stay
GPL-3.0-or-later, as published. A copy of the kit from before that date
stays under the licence it had.

`tpk_raster` was GPL-3.0-or-later until 2026-12-28: it is the rasteriser of
tanmatsu-descent3, a port of a GPL engine, with one routine from
tanmatsu-quake3 (`vec_lit_p()`). Its author is the only copyright holder of
both and put it under MIT here. Checked before the change in the same way:
one author in the history of the files in both ports, and none of the
rasteriser's code lines is in the source of Descent 3. The copies in those
ports stay GPL-3.0-or-later. No other file of theirs changed its licence.

Every file has an SPDX header. `REUSE.toml` covers the files that cannot
have one. The licence texts are in `LICENSES/`. `reuse lint` passes.

## API, one line each

- `tpk_badge_hid`: `badge_hid_init(bsp_queue)` and `badge_hid_deinit()`.
  `badge_hid_take_state(&state, mouse, gamepad)` copies the latest mouse
  and pad state and clears the latched presses and releases.
  `badge_hid_look(&state)` is for a menu: it gives the changes of the
  gamepad one by one, also those that came and went between two looks.
  `gamepad_report_t.numbering` gives the pad's numbering: standard,
  PlayStation (also an ordinary DirectInput pad with twelve buttons) or
  DualShock 3.
  `CONFIG_TPK_BADGE_HID_CORE` is the core of its tasks: 1, or 0 in an app
  whose own busy task holds core 1.
- `tpk_display`: `tpk_display_init(w, h)`, `tpk_display_alloc_buffer(w, h)`,
  `tpk_display_present_async(pic)`,
  `tpk_display_present_async_sized(pic, w, h, stride)` for a picture of
  another size, `tpk_display_picture_busy(pic)`,
  `tpk_display_present_wait[_ms]()`, `tpk_display_set_picture_size()`,
  `tpk_display_set_picture_stride(stride)`,
  `tpk_display_set_pixel_aspect(1.2f)`,
  `tpk_display_set_max_scale(2.0f)` (whole pixels: no larger than this) and
  `tpk_display_get_stats()` (pictures shown, pictures replaced, flips
  without a signal). `tpk_panel_refresh_stats(&stats, restart)`
  (`tpk_panel_refresh.h`) counts the gaps between the panel's refresh
  signals: how many, how many late (`CONFIG_TPK_DISPLAY_LATE_REFRESH_US`,
  17580), the longest and the shortest; a test with nobody at the badge
  writes them to its record, for play and for the menu apart.
  `tpk_display_dump(path, hardware_wrote)` writes the
  picture that went to the panel last to the card, and
  `tpk_display_dump_picture()` one that the caller names.
- `tpk_audio`: `tpk_audio_start(fill_cb)`, `tpk_audio_stop()` and
  `tpk_audio_set_volume()`. The codec rate is `TPK_AUDIO_SAMPLE_RATE`. A
  start at volume 0 leaves the speaker's amplifier off until
  `tpk_audio_set_volume()` gets more than 0; `bsp_audio_set_volume()` does
  not switch it on. `tpk_audio_launcher_volume()` gives the volume that the
  player set in the launcher ("The volume at the start").
- `tpk_audio_ring`: `tpk_audio_ring_start()` and
  `tpk_audio_ring_measure_rate()`, which takes 1.2 s and returns the real
  rate. Then `tpk_audio_ring_write(samples, frames)` or `_mix(cb, frames)`,
  which wait above the high mark. `tpk_audio_ring_low()` says when to skip
  drawing a frame.
- `tpk_sdlog`: `tpk_sdlog_start(path, old_path)`, `tpk_sdlog_flush()`,
  `tpk_sdlog_sync()`, `tpk_sdlog_stop()` and `tpk_sdlog_printf()`. After a
  stop the writer task stays and sleeps, so a line from another core that
  comes late does no harm; `tpk_sdlog_start()` wakes it again. A line can
  be 1023 characters long. A longer one ends in ` [cut]` and keeps its line
  end. The task that logs pays 256 bytes of stack for any line; one of more
  than 255 characters takes a block of PSRAM for a moment.
- `tpk_start.h` (in `tpk_crashlog`): `tpk_start_begin()` first, then
  `tpk_start_step(name)` before each step of the start,
  `tpk_start_step_limit(name, seconds)` for a step with a limit of its own,
  and `tpk_start_done()`. See "A start that hangs".
- `tpk_crashlog`: `tpk_crashlog_pending()` first (`tpk_start_begin()` calls
  it), then `tpk_crashlog_report_file(path)`, or
  `tpk_crashlog_report()` for the log alone, `tpk_crashlog_report_stall()`,
  `tpk_crashlog_watch()`, `tpk_crashlog_progress()`,
  `tpk_crashlog_pause()` and `tpk_crashlog_previous_reset_crashed()`. For code that runs
  outside flash (functions copied to PSRAM), name its range with
  `tpk_crashlog_code_range(from, to)`, or a stall in it is named after the
  wrong function.
  `tpk_crashlog_test_wrapper_fault()` and
  `tpk_crashlog_test_foreign_record()` are for tests of the record. The
  records carry the app's identity (four bytes of the ELF's SHA-256): an
  app drops a record that another app on the badge left.
- `tpk_heartbeat`: `tpk_heartbeat_start(seconds)`,
  `tpk_heartbeat_watch_stack(task)` for at most 4 tasks,
  `tpk_heartbeat_frame()` from the present call and
  `tpk_heartbeat_set_extra(fn)` for the app's own part of the line.
  `tpk_heartbeat_record(path)` switches the test record on,
  `tpk_heartbeat_note(format, ...)` adds a line of the app's own, of any
  length,
  `tpk_heartbeat_quit()` adds the last line, and
  `tpk_heartbeat_note_crash(path)` is for the start after a crash.
- `tpk_profiler`: `tpk_profiler_start(task, core)`,
  `tpk_profiler_stop(path)` and `tpk_profiler_io`. It samples every 10 ms
  at any `CONFIG_FREERTOS_HZ`. For code that runs outside flash (functions
  copied to PSRAM), call `tpk_profiler_code_range(from, to)` before the
  start, or those functions are missing from the backtraces. The sampled
  task may end before `tpk_profiler_stop(path)`: the samples end with it.

- `tpk_picolibc_fix`: nothing to call. With `CONFIG_TPK_PICOLIBC_FIX=y` the
  linker puts it in for every file that the app writes. See "A byte behind
  the file's buffer".
- `tpk_menu`: `tpk_menu_init(&config)` with the machine's name, a function
  that hands out an 800 x 480 picture and one that shows it, and optional
  ones for the volume keys and for the wait. Then `tpk_menu_list(title,
  rows, count, &row)`, `tpk_menu_ask(title, head, text, yes)`,
  `tpk_menu_keys()` and `tpk_menu_pick(path, size, types)`: each waits for
  the player and returns `TPK_CHOOSE`, `TPK_LEFT`, `TPK_RIGHT`, `TPK_BACK`
  or `TPK_CLOSE`. `tpk_menu_note(text, error)` puts a line in the bottom
  bar, `tpk_menu_list_show()` draws a list without waiting, and
  `tpk_menu_device()` says which device opened the menu. See "The menu".
- `tpk_raster`: `tpk_raster_list_init()` and `tpk_raster_band_init()` get
  the memory whose size `tpk_raster_list_bytes()` and
  `tpk_raster_band_bytes()` name. For each picture
  `tpk_raster_list_begin(list, w, h)`, `tpk_raster_add(list, corners, n, face)`
  for each polygon, `tpk_raster_window()` and `tpk_raster_new_depth()` where
  the game needs them, then `tpk_raster_draw(list, band, &next, picture)` on
  each core. `tpk_raster_forget(list, texels)` before a texture goes.
  `tpk_raster_test(scratch)` once at the start.

`badge_hid_*` keeps its names, because konsool-HID and the ports share the
code. Every other name has the `tpk_` prefix, so that no name collides with
an engine's `display_init` or `audio_start`.

## Where each file comes from

| File | From | Changes |
|---|---|---|
| `tpk_badge_hid/src/badge_hid_host.c`, `include/badge_hid_host.h` | tanmatsu-descent `components/badge_hid/` (198c234) | the core of its three tasks from Kconfig (`CONFIG_TPK_BADGE_HID_CORE`, default 1 as before; `BADGE_HID_CORE` as in tanmatsu-amiga 9e7e7fe) |
| `tpk_badge_hid/src/badge_hid_drivers.c`, `include/badge_hid_drivers.h` | tanmatsu-descent (198c234), with konsool-HID `main/badge_hid_drivers.c`/`.h` (4ab163b, 1bb6239) | konsool-HID's three button tables, `gamepad_numbering()` and the triggers from rx/ry on a pad without brake/accelerator. The rule for a pad with twelve buttons is tanmatsu-ink's (3953225). Descent's "parse into a copy" and mouse `valid` stay. |
| `tpk_display/src/tpk_display.c`, `include/tpk_display.h` | tanmatsu-snes `components/snes/port/display.c`/`.h` (8a0f99a: stride, mailbox, refresh flip; descends from tanmatsu-duke3d 9bae467) | duke3d's pixel aspect (9bae467); the wait with a time limit, as in tanmatsu-supaplex (efae91c); statistics; the size goes through the mailbox with its picture (`tpk_display_present_async_sized()`, after ponycamp-demo-2027 `main/ppa_overlay.c`, 1fe6cdf), and the present task paints a buffer's letterbox when the picture's area changes; Kconfig task |
| `tpk_display/src/tpk_panel_refresh.c`, `include/tpk_panel_refresh.h` | tanmatsu-snes `components/snes/port/panel_refresh.c`/`.h` (8a0f99a), which is tanmatsu-devilutionx `components/devilutionx/port/panel_refresh.c` (1e1e891) by way of tanmatsu-amiga (869ea44) | renamed. The `--wrap` is in the component's `CMakeLists.txt`. Without the signal, the flip falls back to the fixed 16.8 ms wait. |
| `tpk_audio/src/tpk_audio.c`, `include/tpk_audio.h` | tanmatsu-duke3d `components/duke3d/port/audio.c`/`.h` (9bae467) | rate, block size and task from Kconfig |
| `tpk_audio/src/tpk_audio_launcher.c` | written for the kit | the settings' names are those of the launcher's `nicolaielectronics/tanmatsu-settings` |
| `tpk_audio_ring/src/tpk_audio_ring.c`, `include/tpk_audio_ring.h` | tanmatsu-snes `components/snes/port/snes_port.c` (803052a): the sound ring, `consumed_now()`, `measure_codec_rate()` | taken out of the emulator, so the mixer call became a copy or a callback |
| `tpk_sdlog/src/tpk_sdlog.c`, `include/tpk_sdlog.h` | tanmatsu-duke3d `components/duke3d/port/sdlog.c`/`.h` (fcb608c) | fsync rule of tanmatsu-redalert `sdlog.c` (60c5825): marked unsynced after a write, synced on a warning, on stop, or 2 s after the last sync |
| `tpk_crashlog/src/tpk_start.c`, `include/tpk_start.h` | tanmatsu-blakestone `main/start.c`/`.h` (b96f0a5) | names for the steps in place of numbers, a limit for each, the step's own task, the report through `tpk_crashlog` |
| `tpk_crashlog/src/tpk_start_entry.c` | tanmatsu-blakestone `main/entry.c` (b96f0a5), first in tanmatsu-quake3 (6a8f08f) | a choice in Kconfig; GPL there, MIT here by its author, who is the only one in its history |
| `tpk_crashlog/src/tpk_crashlog.c`, `include/tpk_crashlog.h` | tanmatsu-scummvm `components/scummvm/port/crashlog.c`/`.h` (21f50cc: 2048-word stall scan, 64 addresses printed 8 to a line, the stall-line overflow fix). That file is tanmatsu-descent's (3162f4d) with those fixes. | the release-build stubs became `CONFIG_TPK_CRASHLOG`, on in every build. ScummVM's PSRAM plugin range became a Kconfig option. Added a guard for `configUSE_TRACE_FACILITY` and `tpk_crashlog_previous_reset_crashed()`. A second panic while the record is written keeps the part that is there. The start after a stall goes to the launcher (tanmatsu-quake3 `main/main.c`, 6e1d446). |
| `tpk_display/src/tpk_display.c`: `tpk_display_dump()`, and `tools/shot2png.py` | tanmatsu-descent2 `components/dxx/port/sdl12_video.c` `sdl12_video_dump()` and `tools/shot2png.py` (91934e3) | the file format is the same. The dump takes the last picture from the present task and honours the stride. The cache is refreshed only when the caller says that hardware wrote the picture. The tool is written anew and needs no Pillow. |
| `tpk_heartbeat/src/tpk_heartbeat.c`, `include/tpk_heartbeat.h` | the test record of tanmatsu-fodder `components/openfodder/port/of_tanmatsu.cpp` (`testLine()`) and `main/main.c`; the stack left in the heartbeat of tanmatsu-descent2 `components/dxx/port/dxx_tanmatsu.cpp` (91934e3) | written anew as one component with a task of its own. The frame rate has no floating point. The largest free internal block and the reset reason's name are added. |
| `tpk_profiler/src/tpk_profiler.c`, `include/tpk_profiler.h` | tanmatsu-redalert `components/vanillaconquer/port/profiler.c`/`.h` (1d1ff4c), with the ring of tanmatsu-snes `components/snes/port/profiler.c` (803052a) | renamed |
| `tpk_raster/src/tpk_raster.cpp`, `include/tpk_raster.h` | tanmatsu-descent3 `components/descent3/port/plugin/d3_raster.cpp`/`.h` and the two structs of `d3_draw.h` (4d2d9e6), whose `lit_p()` is `vec_lit_p()` of tanmatsu-quake3 `components/softgl/raster_vec.h` (6cef1c7) | a C interface that knows no game. The play build's depth ranges and windows are settings, not `#ifdef`s. The caller gives the memory, the size of the picture and the nearest distance. New: addition, textures up to 256x256 (128x128 before), `tpk_raster_forget()`. The self test makes its own noise. |
| `tools/profile_report.py` | tanmatsu-redalert `tools/profile_report.py` (1d1ff4c) | one path in the docstring |
| `tpk_menu/src/tpk_menu.c`, `tpk_menu_draw.c`, `tpk_menu_badge.c`, `include/` | written for the kit, after the design in `emulator-menu-design/DESIGN.md` (rows, order, rules). The gamepad's directions and the repeat of a held key as in tanmatsu-picodrive `main/input.c` (8e1af2e); the mouse's travel as in tanmatsu-openttd `usb_mouse.c` | The look is that of the Commodore 64 app's menu (badgeteam/tanmatsu-c64, `main/src/menuoverlay/Theme.hpp` and `MenuController.cpp`, GPL-3.0-or-later): its colours and measurements, none of its code |
| `tpk_menu/src/tpk_menu_font.c` | pax-gfx 1.1.2 (robotman2412/pax-graphics d0e7d4e, MIT), `src/fonts/font_bitmap_sairaregular.c`: Saira Regular, Copyright 2020 The Saira Project Authors, OFL-1.1 | drawn by pax-gfx on the PC at 18 (one to one) and at 22 (scaled), each letter kept as 4 bits a pixel (`tools/make_font.c`) |
| `tpk_menu/src/tpk_menu_icon.h` | Nicolai-Electronics/tanmatsu-launcher `fat/tanmatsu/icons/f1.png` (98acfb4, MIT) | its colour and its mask at 4 bits a pixel (`tools/make_icon.py`) |
| `tpk_picolibc_fix/src/tpk_picolibc_fix.c` | tanmatsu-keen `components/picolibc_put_fix/` (361935d), also in tanmatsu-forsaken and tanmatsu-eliteforce | a choice in Kconfig, because an app that points ESP-IDF at the kit's components links them all |
| `port-kit.mk` | tanmatsu-snes `Makefile` (8a0f99a) and tanmatsu-c64 `Makefile` (6a1c065), both from Nicolai Electronics' tanmatsu-template | slug length check; refuses serial access for Tanmatsu |
| `examples/minimal/` | the scaffold of tanmatsu-snes (8a0f99a): `Makefile`, `CMakeLists.txt`, `sdkconfigs/`, `partition_tables/16M.csv` | Tanmatsu only, no Konsool |

All siblings are by Anne Jan Brouwer, except the files that name other
authors: `badge_hid_host.*` (Espressif Systems, Badge.Team),
`badge_hid_drivers.*` (chegewara, Badge.Team), `tpk_menu_font.c` (The Saira
Project Authors, Julian Scheffers) and `tpk_menu_icon.h` (Nicolai
Electronics). Every file keeps the licence
it had, but for the four components and the tool that went from
GPL-3.0-or-later to MIT ("Components and licences").

## Pinning the kit in a port

Add the kit as a submodule and point ESP-IDF at its components:

```
git submodule add https://github.com/annejan/tanmatsu-port-kit port-kit
```

```cmake
# CMakeLists.txt, before project()
set(EXTRA_COMPONENT_DIRS ${CMAKE_CURRENT_LIST_DIR}/port-kit/components)
```

```make
# Makefile: last line. Remove the Makefile's own badgelink, install,
# install-metadata, install-sd, run, flash, flashmonitor, erase and monitor.
include port-kit/port-kit.mk
```

You can also pin each component by commit in `main/idf_component.yml`:

```yaml
  tpk_display:
    git: https://github.com/annejan/tanmatsu-port-kit.git
    path: components/tpk_display
    version: <commit>
```

Each component's `idf_component.yml` lists its registry dependencies:
`badgeteam/badge-bsp`, `usb_host_hid` and `badgeteam/hid-host`.

## Wiring, in the order of `examples/minimal/main/main.c`

1. `tpk_start_begin()` first thing in `app_main()`, and `tpk_start_step()`
   before each step that follows, up to `tpk_start_done()` before the game's
   loop.
2. Initialize the BSP with `num_fbs = 2` and RGB565. `num_fbs = 1` saves
   768,000 bytes of PSRAM: `tpk_display` then draws into the buffer on
   screen, and a picture may show a seam while it changes. Mount the card and
   retry 3 times. Call `tpk_sdlog_start()`. Log the build stamp
   (`esp_app_get_elf_sha256()`). Call `tpk_crashlog_report_file()` and
   `tpk_sdlog_flush()`. If the previous run crashed or stalled, or its start
   hung (`tpk_start_begin()` was true), stop the log and go to the launcher.
3. `tpk_crashlog_watch()`, and call `tpk_crashlog_progress()` from the
   event pump. A stall detector that nothing feeds restarts a healthy game
   after 30 s. The start after that restart reports the stall and goes to
   the launcher, so a stall in the start-up cannot loop
   (`TPK_CRASHLOG_STALL_TO_LAUNCHER`).
   Then `tpk_heartbeat_watch_stack()` for the game's task and
   `tpk_heartbeat_start()`. Call `tpk_heartbeat_frame()` from the present
   call.
4. Set the volume ("The volume at the start"), then start the audio, before
   the first frame. For a game that makes sound each
   frame, measure the rate and mix at the measured rate.
5. Exit path: `tpk_crashlog_pause(true)`, `tpk_heartbeat_quit()`, stop the audio, call
   `tpk_display_present_wait_ms(500)`, stop USB (power off only when
   `badge_hid_deinit()` returns `ESP_OK`), flush and stop the log, then
   `bsp_device_restart_to_launcher()`.

## Settings

The Kconfig menus are under "Tanmatsu port kit". They hold task names,
cores, priorities and stacks, the flip timing, the audio rate and block
size, the ring marks, the stall limits, and these switches:

- `TPK_BADGE_HID_NO_NAVIGATION` (default on)
- `TPK_DISPLAY_REFRESH_SIGNAL` (default on)
- `TPK_CRASHLOG` (default on)
- `TPK_CRASHLOG_STALL_TO_LAUNCHER` (default on)
- `TPK_START_ENTRY` (default off)
- `TPK_PICOLIBC_FIX` (default off)

After an update of the kit, run `make reconfigure` once: a plain build
keeps the old `sdkconfig`, and a new option then has no value.

The kit needs these in the app's `sdkconfigs/`. The example has all of
them:

- `CONFIG_LCD_DSI_ISR_IRAM_SAFE=y`, for the refresh callbacks.
- `CONFIG_ESP_SYSTEM_PANIC_PRINT_REBOOT=y` (debug) or
  `CONFIG_ESP_SYSTEM_PANIC_SILENT_REBOOT=y` (release). Not
  `PANIC_PRINT_HALT`.
- `CONFIG_FREERTOS_USE_TRACE_FACILITY=y`, for the stall detector, in the
  release fragment too. Without it `tpk_crashlog_watch()` does nothing. The
  compiler then warns at the call ("no stall detector"). Up to 0.2.1 the
  example's release fragment switched it off, and a release that copied it
  has no stall detector.
- `CONFIG_ESP_SYSTEM_ALLOW_RTC_FAST_MEM_AS_HEAP` not set.

A port whose `linker.lf` moves `.bss` to PSRAM must not move the audio
buffers there. Check in `application.map` that `.bss.block` (`tpk_audio`)
and `.bss.ring` (`tpk_audio_ring`) have an internal address (0x4ff…). In the
example they do.

## The volume at the start

A game starts at the volume that the player set in the launcher. The
launcher keeps two, for the speaker and for headphones;
`tpk_audio_launcher_volume()` gives the one for what is plugged in. In
`app_main()`, after `nvs_flash_init()` and `bsp_device_initialize()`:

```c
const int saved = my_settings_volume();  // -1: the player set none in this game
tpk_audio_set_volume(saved >= 0 ? saved : tpk_audio_launcher_volume());
...
tpk_audio_start(fill);                   // it starts at that volume
```

The rules, the same for every port:

1. A volume that the player set in the game wins, for the speaker and for
   headphones. Without one the launcher's counts, and it is read again at each
   start.
2. A game saves its volume only when the player changed it there, with the
   volume keys or in its menu. A settings file that is written for another
   reason has "none" for the volume (leave the line out, or -1). Else the first
   save makes the launcher's volume of that day the game's for good.
3. A port whose older version saved its fixed volume without being asked takes
   a saved value that is that fixed volume for "none", once.
4. 0 is a volume: the player wants silence. It is not "no value", and no port
   makes something else of it.
5. No value in the launcher is `TPK_AUDIO_LAUNCHER_DEFAULT`, 100: what the
   launcher plays at then. It had 50 up to its v0.2.6.
6. A game never writes the launcher's volume.
7. A test with nobody at the badge sets its own volume after this.

The first call reads the flash chip. A task with its stack in PSRAM must not
do that, so a game with such a task makes the first call in `app_main()`.
Later calls do not read the flash chip: a game that hears the headphone plug
(`BSP_INPUT_ACTION_TYPE_AUDIO_JACK`) calls it again there.

The number is the same loudness as in the launcher, so nothing is converted.
Both give it to `bsp_audio_set_volume()`, and every badge-bsp from 1.6.1 to
2.2.1 makes 0.7 x 255 / 100 = 1.785 steps of the codec's register of a percent.
The badge-bsp before 1.5.0, up to the launcher's v0.2.6, made 1.8 steps of it:
at most one step of 0.5 dB apart. (Only 1.5.0 had no factor: 100 there is 38 dB
more. No released launcher asks for it.) One percent is about 0.9 dB, so 60 is
36 dB below 100.

## A run with nobody at the badge: the picture and the test record

Two things say what a run did when nobody looks and the camera shows
nothing. Both work in a release build, because none of their work is inside
a log call. A release build compiles a log call out with its arguments: a
function that is called in the argument list is then never called.

**The picture.** `tpk_display_dump("/sd/<game>/shot.raw", false)` writes the
picture that went to the panel last, as the game made it. The file does not
show the panel's scale and turn. Call it from the task that draws. Pass
`true` when the PPA or a DMA filled the picture (a palette conversion): the
CPU's cache is then refreshed first (`esp_cache_msync`, memory to cache),
which needs a buffer of `tpk_display_alloc_buffer()`. On the PC:

```
tools/shot2png.py shot.raw            # writes shot.png
tools/shot2png.py shot.raw out.png swap
```

A 320x240 picture is 154 KB. The write takes frames: do not read a frame
rate from a heartbeat that holds a dump.

**The test record.** The heartbeat makes one line every few seconds, here
with the record's first and last line:

```
start: application ee1a3d2-dirty, built Dec 25 2026 17:53:35, ELF 563935fe6, reset reason 3 (restart by software), internal 355811 free, PSRAM 31421344 free
6518 ms: 60.1 fps, internal 320679 free (least 311451, largest block 245760), PSRAM 30958804 free (least 30958804), stack main 6900 left; 60.1 shown, 0 replaced, ...
9067 ms: frame 302
12759 ms: quitting to the launcher
```

These lines are from the example's release build on the badge
(2026-12-25). "stack main 6900 left" is the fewest free bytes the stack of
the task `main` ever had. The text after the `;` is the app's own part.
The first line of a run covers the start-up, so its frame rate is low.
"least" is the least free heap since the reset, or since the heartbeat started
("The least free heap", below). Name the game's task with `tpk_heartbeat_watch_stack()`:
a level load that fills the stack shows here before it overflows. A debug
build has the line in its log. A build without a log makes no line, until
`tpk_heartbeat_record("/sd/<game>/record.txt")` switches the record on.
The record then gets:

- `start: ...` with the build, the ELF stamp, the reset reason and the heap;
- the heartbeat lines;
- the app's own lines, `tpk_heartbeat_note("picture %d saved", n)`;
- `quitting to the launcher` from `tpk_heartbeat_quit()`;
- `start: the run before this one crashed`, from
  `tpk_heartbeat_note_crash(path)` in the start that follows a crash. It
  adds the line only when the file is there.

Switch the record on only for a test, when a trigger file on the card asks
for it. Remove the file before the test: lines are added at the end. The
file is closed after each line, so a crash loses none. An app that calls
neither `tpk_heartbeat_start()` nor `tpk_heartbeat_record()` has no task
and no file, and `tpk_heartbeat_frame()` is one add.

**The least free heap.** With ESP-IDF v6.0.2 "least" counts from the reset.
With v6.1 and later it counts from the first call of `tpk_heartbeat_start()`
or `tpk_heartbeat_record()`, for internal RAM and for PSRAM: call one of them
early in `app_main()`. What the app used and gave back before that call is not
in it. v6.1 counts the pool of `CONFIG_SPIRAM_MALLOC_RESERVE_INTERNAL` as
empty from the start, so its own value is too low by that pool, 64 KB in the
example. The heartbeat therefore starts the count again, once, with
`heap_caps_monitor_local_minimum_free_size_start()`:

- `heap_caps_get_minimum_free_size()` gives the repaired value in the whole
  app from then on. An app without the heartbeat, or before it, must start the
  count itself.
- An app may start the count again itself, for one level. The heartbeat's
  "least" then counts from there too.
- After `heap_caps_monitor_local_minimum_free_size_stop()` the value is
  ESP-IDF's own again, too low by the pool, until the app starts the count
  again.
- The first call of the heartbeat also ends what an app counted before it.

## The menu

`tpk_menu` is one menu for every emulator, so that the power button, the
pad's buttons and the mouse do the same in each. The game stands still
while it shows. Each call waits for the player and returns what they did;
the app does it, makes its rows again and calls again:

```c
static tpk_menu_config_t menu = {
    .machine = "Mega Drive",
    .picture = free_menu_picture,  // an 800 x 480 RGB565 picture that the panel does not hold
    .show    = show_menu_picture,  // tpk_display_present_async_sized(picture, 800, 480, 800)
    .volume  = volume_step,        // the volume keys
};
tpk_menu_init(&menu);
...
int row = 0;
for (;;) {
    const tpk_row_t rows[] = {
        {.label = "Back to the game"},
        {.label = "Save", .value = slot_text, .change = true},
        {.label = "Options"},
        {.label = "Leave"},
    };
    const tpk_did_t did = tpk_menu_list(game_name, rows, 4, &row);
    if (did == TPK_CLOSE || did == TPK_BACK) break;  // back to the game
    ...
}
```

- **Keys.** Up and Down move and go round. Left and Right change a value
  (`TPK_LEFT`, `TPK_RIGHT` on a row with `change`), or turn a page in a
  long list. Enter or a space bar chooses. Esc or Backspace goes back. The
  power button, or Esc with Fn, closes the menu from every page
  (`TPK_CLOSE`). F1 shows the page with the keys. The volume keys call
  `volume`. A letter or a digit jumps to the next row that starts with it.
- **Gamepad.** The D-pad or the left stick moves, the bottom button
  chooses, the right button goes back, Home or Select with Start closes.
- **Mouse.** The row under the pointer is the chosen one. A click chooses;
  on a value it changes it, on `<` back. The wheel moves the chosen row,
  the right button goes back.
- **A key that is held** comes again after 350 ms, then every 90 ms, and
  from 1.2 seconds on every 35 ms. It stops at the end of a list (a new
  press goes round) and at once when it is let go. A step that comes
  late is not made up for. These are the values of the Commodore 64
  app's list, which the owner tried by hand.
- **A list** keeps two rows in sight past the chosen one, and stands
  where it was when the player comes back: each of an app's lists has a
  place of its own, by its title, so a long page of options does not move
  when the list of one of its rows closes. Left and Right turn a page,
  less one row to keep one's place, and the chosen row keeps its place
  on the page. A step draws only the rows
  that changed: each picture is remembered by what is in it, so the app
  must hand out its pictures for the menu only while the menu shows. In a
  list of 500 names with 13 on a page, a step is 47,045 pixels and a step
  that moves the list 299,613, against 409,079 for the whole page (the
  test prints them).
- **The bottom bar** shows the keys of the device that was used last, or
  the `help` of the chosen row, or a note (`tpk_menu_note()`).
- **Opening the menu is the app's own line**, in the place where it reads
  its keys. The menu takes what is in the BSP's queue while it shows: an
  app that keeps a table of the keys that are down forgets them when it
  opens the menu, since their releases go to the menu. A button that is
  down when the menu opens is not a press there.
- **A short press is not lost** while the app reads a folder or draws a
  page: each change of the gamepad waits for the menu, up to 16 of them and
  up to 3 seconds, and a click of the mouse waits with the way the pointer
  went. What the app itself read of the gamepad or the mouse
  (`badge_hid_get_state()`, `badge_hid_take_state()`) does not come to the
  menu as well. So an app that reads the state between two lists, only to
  see whether a gamepad is there, calls
  `badge_hid_take_state(&state, false, false)`: that takes nothing.
- **The look** is all in `src/tpk_menu_draw.c`, with its colours and
  measurements in one table at the top. It is the look of the Commodore
  64 app's menu. The letters are Saira Regular in the pixels that pax-gfx
  has for it, so the menu needs no pax-gfx: a page with the same words
  drawn by pax-gfx and by `tpk_menu` is the same in every pixel of its
  rows.
- **A machine's own touch**, both optional: `accent`, one colour in
  place of the blue (the chosen row's bar, the values, the scrollbar), and
  `mark`, 24 x 24 pixels before the machine's name, in that colour.
  `tools/make_mark.py three > main/mark.h` writes a mark: own, simple
  shapes (three buttons, four buttons, a flat pad, a handheld, a disk, a
  prompt, a heart), no maker's logo. Without them the menu is the common
  blue with no mark. **The emulators use the common blue**: PicoDrive and
  the Amiga emulator set neither, so that every machine's menu looks the
  same. They were tried with a colour and a mark each (gold with three
  buttons, orange with a disk), and one colour for all was chosen on
  2026-12-28. The option stays for an app that is no emulator. Take a
  colour with a contrast of 4.5 to 1 or more on the chosen row's ground
  (`1F242E`). Red is for errors only: it stands on the ground and on the
  bars, never on a row.
- **It needs** `CONFIG_TPK_BADGE_HID_NO_NAVIGATION=y` (the default), or a
  gamepad's moves come twice. An app with USB code of its own turns
  `CONFIG_TPK_MENU_BADGE` off and writes the four functions of
  `tpk_menu_port.h`.
- **The test** runs on the PC, through the BSP's own event structure and
  `tpk_badge_hid`'s own report: `components/tpk_menu/test/run.sh
  [folder for pictures]`, with `TPK_MANAGED` set to an app's
  `managed_components`. A small app with a console's rows is played by the
  keys only, by a gamepad only and by a mouse only; then the rules one by
  one and a list of 500 names. Every picture that was drawn in parts is
  compared with the whole page drawn anew. `test/script.h` is the scripted
  badge: an app's own menu can be tested with it too.

## The rasteriser

A picture is a list of convex polygons, in pixels with 1/w at each corner.
Each core draws bands of 12 lines in internal memory and copies them to the
picture. Solid faces are drawn from the last to the first with a depth test,
so a game that lists from far to near pays little for what is hidden. Then
come the faces with holes, the blended ones and those that add, in their
order.

- Memory: 422 kB for a list of 2,600 polygons, in PSRAM, and 29 kB for the
  band of each core, in internal memory. With two lists the game fills one
  while the other core draws the picture before.
- Textures: 1555 or 4444, a power of two on each side, 2 to 256 wide and 1
  to 256 high, with the smaller levels behind the first. A texture is read
  from where it is: keep the levels small enough for the cache.
- Clip at the near plane first. The rest is cut here.
- `depths = 8`: `tpk_raster_new_depth()` is a clear of the depth buffer
  without a clear, for a cockpit or a map over the world.

Proof so far, all on a PC. `components/tpk_raster/test/host_test.cpp` checks
the C code: each size of texture texel by texel, a wall in perspective,
addition, depth, windows, and 6,000 random pictures with the address
sanitizer, equal from one thread and from two. Against tanmatsu-descent3's
rasteriser, 10 captured frames of the game and 6,000 random lists are equal
byte for byte, with one depth range and with eight. In a simulator of the
badge's processor, with the badge's compiler, the 10 frames are equal too,
the vector code gave the results of the C code in every row of
`tpk_raster_test()`, and a picture of 400x240 costs 32.2 ms on one core
against 32.0 ms before the change.

**It has not run on the badge in this form.** Descent 3's own copy has. Log
the result of `tpk_raster_test()` in each port: 0 is a pass, and with any
other number the C code draws, slower but right. The word `raster` in the
example's trigger file does it with nobody at the badge.

## A start that hangs

Until the first picture the panel keeps the launcher's blue. A start that
waits there for ever looks like a crash, but it is no panic: nothing restarts
the badge, and nothing is left behind. Such waits exist: the clock and the
lanes of the panel, a read from the panel, and a busy I2C bus have loops
without an end in ESP-IDF 6.0.2. Seen once on the badge with a released game;
its cause is not known.

`tpk_start_step("card")` writes the name of the step to RTC memory and gives
it `CONFIG_TPK_START_STEP_SECONDS` (20). When the time is over, a timer keeps
where the task of that step waits and restarts the badge into the app. That
start is for the report only, as after a crash:

```
Version v0.3.0, ELF 012345678, reports what ended its last run (reset reason 3)
The last start of this app (01234567) hung for 20 s in its step 'badge'
Task 'main' was ready, MEPC 0x4001a2b4 RA 0x4001a2b0
Code addresses on its stack: 0x4001a2b0 0x40012c44
```

(The numbers are made up.) If the start for the report hangs too, the badge
goes to the launcher without one. After a crash in the start the report names
the step as well.

- **The file.** `tpk_crashlog_report_file("/sd/game/crash.txt")` writes the
  report of a crash, a stall or a hang to a file, in every build. It needs no
  log and no log level. A start after a good run does not touch the file, and
  the report before this one is kept as `crash.old.txt`.
- **A step that may take long.** Name it again for each try (the card), or
  give it a limit of its own. A question to the player gets 0, no limit.
- **After `tpk_start_done()`** the stall detector is what looks. Call
  `tpk_crashlog_watch()` before it.
- **Before `app_main()`** there is no limit from the kit and no report. In
  ESP-IDF's source the bootloader's watchdog runs until the last step before
  `app_main()`; what it does on the badge was not tried.
  `CONFIG_TPK_START_ENTRY=y` adds a mark that a debugger can read
  (`tpk_start_marks.entry`), and drops the flash cache lines that the AppFS
  bootloader can leave with the wrong bytes. An app with an entry point of
  its own (`main/entry.c` and `-Wl,-e`) takes that out first.
- **The panel's reads.** `mipi_dsi_abstraction` has an option that limits
  them, `CONFIG_MIPI_DSI_ABSTRACTION_USE_VENDORED_ESP_HAL_LCD` (default
  off). It was not tried with the kit, and it is not known whether those
  reads caused the hang that was seen.

Test it with the example: `hang`, `crash` or `stall` in the trigger file. On
2026-12-30 its release build ran on the badge with each of the three and with
a good start, all with `CONFIG_TPK_START_ENTRY=y`. Each fault left its report on
the card and ended in the launcher; the good start left none. A second hang in
the start that reports was only tested on a PC.

An app that already uses the kit works as before after an update: without
`tpk_start_begin()` no step has a limit, and `tpk_crashlog_pending()` and
`tpk_crashlog_report()` do what they did. To switch: replace the first by
`tpk_start_begin()`, the second by `tpk_crashlog_report_file()`, name the
steps, and set `CONFIG_FREERTOS_USE_TRACE_FACILITY=y` in
`sdkconfigs/release`. Then delete `sdkconfig_tanmatsu-release` before the
build: that file keeps the old value, and `make reconfigure` does not change it.

## What a second fault in the panic handler did

ESP-IDF counts the entries of its panic handler and restarts without a word
more at the third (`esp_panic_handler_increment_entry_count()`: "Panic
handler entered multiple times"). The kit's wrapper used to set the record's
magic last. A fault in the wrapper, such as a read through a stack pointer
that went wrong, came back to the wrapper, faulted at the same place, and
the badge restarted with no record. The app then started as after a clean
exit, and a crash in the start-up looped (tanmatsu-gta build 2).

The wrapper now sets a "recording" magic first and writes the fields in the
order of their risk: registers, reason, task name, stack. A second panic in
the same run keeps what is there and goes to ESP-IDF's handler. The next
start reports the part ("A second fault cut this record short") and goes to
the launcher. The wrapper does not run from RAM, and need not: ESP-IDF turns
the flash cache back on before it calls `esp_panic_handler()`
(`panic_enable_cache()`), and its own handler is in flash too.

Tested on the badge with the example: `fault` in the trigger file.

## A stack that overflows is in the crash record

ESP-IDF's stack guard stops a task whose stack pointer leaves its stack, and
the panic (`Stack protection fault`, MCAUSE 0x1b) goes through the kit's
wrapper like any other. A record from the badge, of a game task with its
stack in PSRAM (tanmatsu-tyrian, 2026-12-26):

```
W (2937) crashlog: The previous run of this app (21e3b1b0) crashed: 'Stack protection fault' on core 0 in task 'ty-game'
W (2937) crashlog: MEPC 0x40027d44 RA 0x4002dbfc SP 0x48239c10 MCAUSE 0x0000001b MTVAL 0x00000000
```

Two things make it look as if there is no record (tanmatsu-rct noted so):

- **The report is in the log of the start in between.** The badge starts the
  app again after the crash. That start writes the report and goes to the
  launcher by itself. When you then start the app, its log is a new file, and
  the report is in the old one (`log.old.txt`). One more start and it is gone.
- **"Code addresses on the stack" can be missing.** The words at the stack
  pointer are the large array that did not fit. MEPC and RA name the function.

Test it with the example: `stack` in the trigger file.

## A byte behind the file's buffer

picolibc's `fwrite()` can fill a file's buffer to the last byte with small
writes and leave it full. The next `fputc()`, `fputs()` or `fprintf()` on
that file then stores one byte behind the buffer, in the head of the next
heap block, and a later `malloc()` crashes: some saved games of Descent 3
and Commander Keen did it, always the same ones, because the lengths of the
pieces decide it. ESP-IDF 6.0.2 has picolibc 1.8.10, and every release up to
1.8.12 has the fault (picolibc issue 1374, repaired by pull request 1375).

`CONFIG_TPK_PICOLIBC_FIX=y` in the app's `sdkconfigs/` puts a function in
the place of `__bufio_put()` that empties a full buffer first. Use it in an
app whose engine writes files both ways. An app with a copy of its own
(`components/picolibc_put_fix`) removes that copy first.

Which ports need it, as read in their sources and measured for some:

- Commander Keen: about 8 in 100 saves inside a level of Keen 1 to 3.
  Forsaken: its own file layer over `funopen()`, where a buffer always has
  128 bytes. These two and Elite Force have the copy now, and the option
  takes its place when they take a kit that has it.
- Doom: Hexen's map files, about 1 in 8000.
- OpenDUNE: a save with 65 units or more. It does not use the kit yet.
- Not Descent 3: its file layer writes with `fwrite()` only since its own
  repair. The option does no harm there.
- Not Fallout, Rednukem, NBlood, OpenTyrian and Total Annihilation, as long
  as they set `CONFIG_FATFS_VFS_FSTAT_BLKSIZE=8192`: what they write both
  ways is smaller than that buffer. With 0, the default, it has 128 bytes
  and they need the option.
- A port that is not named here and saves with its engine's own code: switch
  it on, unless you have read that no file is written both ways.

- With newlib the option is not there and the component is empty.
- With a repaired picolibc the buffer is never full at that place, and the
  function only passes the byte on. No version number tells yet which
  release that is.
- To check a build: `fdopen()` in the disassembly of `application.elf` names
  `__wrap___bufio_put`.
- An app for GraceLoader gets its files from the loader, and a repair in the
  app does nothing there.

Proof: the badge's own `libc.a` in a simulator with a checked heap, 461
files of mixed writes: 62 wrong accesses without it, none with it, and every
file equal to the PC's. On the badge, tanmatsu-keen's copy: 132 saves with
the heap whole after each.

## The tests on the PC

`test/run.sh` builds the small tests with `gcc` and the address sanitizer
and runs them. Each includes its component's source; `test/stubs` has the few
headers of ESP-IDF that they need. One plays short presses and clicks to
`tpk_menu` through `tpk_badge_hid`. `tpk_menu` and `tpk_raster` have tests of
their own, named in their sections.

## Building the example

```
cd examples/minimal
echo /path/to/esp-idf-v6.1.1 > .IDF_PATH
make build                # debug
make build RELEASE=1      # release
make install && make run  # on the badge, over badgelink only
```

Tests with nobody at the badge: put one word in `/sd/tpk-minimal/autorun.txt`
and start the app. It does the test 2 s after the start and removes the
file. The log is `/sd/tpk-minimal/log.txt`; the run before it is
`log.old.txt`. The report of `crash`, `fault`, `stack`, `stall` and `hang` is in
`/sd/tpk-minimal/crash.txt` as well, in a release build only there.

| Word | Key | What it does | What to find |
|---|---|---|---|
| `shot` | | writes the picture on the panel to `shot.raw`, then the launcher | `tools/shot2png.py shot.raw` gives the colour bars and the grey ramp |
| `record` | | the test record in `record.txt`, a line every 2 s for 9 s, then the launcher; also in a release build | `start:` with the reset reason, four heartbeat lines with `stack main`, `frame N`, `quitting to the launcher`. After a `crash` run: `start: the run before this one crashed` |
| `raster` | | compares the rasteriser's vector code with C, draws a room for 240 pictures on one core and then on both, then the launcher | `RASTER rows that differ from C: 0` with the time of a picture, and `raster.raw` for `tools/shot2png.py` |
| `sizes` | F3 | pictures of 320x240, 160x120 and 320x200, each for 2 s, then the launcher | "AUTORUN done", about 60 frames/s shown, no PPA warning |
| `crash` | F1 | a store through a null pointer | the next start logs "The previous run crashed" and goes to the launcher |
| `fault` | | the same, with a second fault while the record is written | also "A second fault cut this record short" |
| `stack` | | a task with more on its stack than it has | the next start logs "crashed: 'Stack protection fault'" with the task `deep`, and goes to the launcher |
| `faults` | | a line of 400 characters in the log and in the record, a profile of a task that ends, a file buffer that is exactly full, a start of the sound at volume 0, then the launcher | the long line with `\|END`, "FAULTS the next line" on a line of its own, three lines that end in `passed`, "AUTORUN done" |
| `stall` | F2 | stops feeding the stall detector | after 30 s a restart; that start logs "The previous run stalled" and goes to the launcher |
| `hang` | | stops for ever in a step of the start | after 20 s a restart; that start logs "hung for 20 s in its step 'hang on purpose'" and goes to the launcher |
