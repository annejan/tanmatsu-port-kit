# Changes

Versions are the git tags. What a port must do for an update is under each.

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
