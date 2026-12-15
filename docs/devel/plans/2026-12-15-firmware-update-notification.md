# Firmware update on the notification bell

Status: planned, not started. Branch: `feature/firmware-update-buttons`.

## Want

When the firmware's updater finds packages waiting, the touchscreen says so
without anyone opening Settings: a notification lands on the bell with the
waiting count, and tapping it offers Update, which runs the same install as
the Settings → Updates "Install Update" row (the firmware refuses mid-print).

## What exists

- `UpdatesSettingsOverlay` (`src/ui/ui_settings_updates.cpp`) sends
  `HELIX_FIRMWARE_UPDATE_CHECK_CMD` / `_INSTALL_CMD` / `_AUTOCHECK_CMD` and
  reads the firmware's `check:` / `install:` / `autocheck:` console lines.
  It subscribes to `notify_gcode_response` only once the overlay has opened
  (`subscribe_firmware_console`), so a status line printed by the firmware's
  twice-daily check while the overlay was never opened is never seen.
- `UpdateChecker` (`src/system/update_checker.cpp`) already raises an
  actionable "Update Available" notification
  (`ui_notification_info_with_action(..., "show_update_modal")`), but only
  for HelixScreen's own release channel, which is off when updates are
  firmware-managed (`updates_externally_managed()`).

## Open questions (settle before building)

1. Where the console listener lives so it runs from startup: move the
   `check:` parsing out of the overlay into a small always-on owner, leaving
   the overlay as a view of it.
2. How the firmware announces a result its own check found with no screen
   asking: the twice-daily check must print a `check:` line (Reforge
   `anvil-update.sh` / update-check service), or HelixScreen asks once after
   connect.
3. The count on the bell: does the notification system already badge by
   unread count, or does this need a count in the notification itself.
4. The action: reuse the existing install confirm modal.
5. No duplicate notification for the same waiting set on every check.

Needs a binary build (HelixScreen) plus a Reforge updater change; batch with
the next binary build.
