# Changes

Versions are the git tags. What a port must do for an update is under each.

## 0.4.3 (2027-01-01)

- `tpk_badge_hid`: on a Stadia controller each trigger also pressed the other
  one. It sends a trigger as an axis and as a button, and buttons 19 and 20 had
  each other's names: the left trigger presses 20, the right one 19. Found by
  hand in a port where one trigger fires and the other jumps. The test now has
  the descriptor and reports of a real controller. Nothing changes for
  controllers that do not use buttons 19 and 20.
- After an update nothing has to change in a port. A port with its own copy of
  `badge_hid_drivers.c` needs the same change in `standard_names`.

## 0.4.2 (2026-12-31)

- `tpk_heartbeat`: with ESP-IDF v6.1 and later the "least" free internal RAM
  was too low by the pool of `CONFIG_SPIRAM_MALLOC_RESERVE_INTERNAL`, 64 KB in
  most ports. It is right now, and counts from the first call of
  `tpk_heartbeat_start()` or `tpk_heartbeat_record()`, not from the reset; the
  same holds for PSRAM. With v6.0.2 nothing changes. On the badge the example
  now shows 292 KB free and least 283 KB; before it was least 218 KB.
- After an update nothing has to change in a port. A port on v6.1 that calls
  `heap_caps_monitor_local_minimum_free_size_start()` only for this fault can
  leave that call out: README.md, "The least free heap".

## 0.4.1 (2026-12-31)

- The kit builds with ESP-IDF v6.1.1: `tpk_display` uses the
  new name of the panel's signal, `on_frame_buf_complete`, from v6.1 on. With
  v6.0.2 nothing changes.
- The example is built with ESP-IDF v6.1.1. An app of its size grows by 16 KB
  in a release build and 26 KB in a debug build.
- After an update nothing has to change in a port, with either version.
- On the badge with v6.1.1: the example's own tests for the record, the faults,
  the rasteriser, the picture sizes, a crash and a stall passed, at 60 pictures
  a second. With v6.0.2 this version was built, not run.

## 0.4.0 (2026-12-31)

- `tpk_audio_launcher_volume()`: the volume that the player set in the
  launcher, for the speaker or for headphones. A game starts at it when the
  player set none in the game.
- After an update a port sounds as before. To take the launcher's volume it
  calls `tpk_audio_set_volume(tpk_audio_launcher_volume())` before
  `tpk_audio_start()`, in place of a fixed volume, and saves a volume of its
  own only when the player changed it: README.md, "The volume at the start".
  On a badge where nobody set a volume in the launcher that is 100.

## 0.3.1 (2026-12-30)

- `tpk_menu`, `tpk_badge_hid`: a short press of a gamepad's button and a
  click of the mouse are no longer lost while the app reads a folder or draws
  a page. New: `badge_hid_look()`.
- `tpk_display_picture_busy(NULL)` is false, also while nothing is shown.
- After an update nothing has to change in a port that uses the menu with
  `CONFIG_TPK_MENU_BADGE`. A port that writes `tpk_menu_port_usb()` itself
  calls `badge_hid_look(&state)` there, in place of
  `badge_hid_take_state(&state, true, true)`: one line. In the game it keeps
  `badge_hid_take_state()`.

## 0.3.0 (2026-12-30)

- `tpk_crashlog`: names and a time limit for the steps of an app's start
  (`tpk_start.h`). A start that hangs ends in a restart, a report and the
  launcher.
- `tpk_crashlog_report_file(path)`: the report of a crash, a stall or a hang
  in a file on the card, also from a release build without a log.
- `CONFIG_TPK_START_ENTRY` (off by default): an entry point that drops the
  flash cache lines the AppFS bootloader left.
- The compiler warns where `tpk_crashlog_watch()` is called in a build without
  `CONFIG_FREERTOS_USE_TRACE_FACILITY`: there it does nothing. The example's
  release settings have it on now.
- After an update nothing has to change in a port. To use the new parts:
  README.md, "A start that hangs".

## 0.2.1 (2026-12-30)

- `tpk_display` with one panel buffer (`num_fbs = 1`) draws into that one.

## 0.2.0 (2026-12-29)

- New: `tpk_picolibc_fix`, `tpk_display_set_max_scale()` and
  `tpk_panel_refresh_stats()`.
- `tpk_audio`: a start at volume 0 leaves the amplifier off.
- Repairs in `tpk_sdlog`, `tpk_heartbeat`, `tpk_profiler` and
  `tpk_badge_hid`; the history has each.

## 0.1.0 (2026-12-28)

- The first version.
