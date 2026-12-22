// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "async_lifetime_guard.h"

#include <charconv>
#include <optional>
#include <string>

namespace helix {

/// One package step of a firmware update install: the updater's
/// "install: progress <step>/<total> <package>" line, with "install:" and the
/// respond prefix already removed (@p status starts at "progress").
struct FirmwareInstallStep {
    int step = 0;
    int total = 0;
    std::string package;
    int percent() const {
        return total > 0 ? step * 100 / total : 0;
    }
};

/// Header-only so the Updates overlay, which the ESP32 build also compiles,
/// can use it without linking the watcher. nullopt for any other status.
inline std::optional<FirmwareInstallStep> parse_firmware_install_step(const std::string& status) {
    static constexpr char kPrefix[] = "progress ";
    if (status.rfind(kPrefix, 0) != 0) {
        return std::nullopt;
    }
    const char* p = status.data() + sizeof(kPrefix) - 1;
    const char* end = status.data() + status.size();
    FirmwareInstallStep out;
    auto r = std::from_chars(p, end, out.step);
    if (r.ec != std::errc{} || r.ptr == end || *r.ptr != '/') {
        return std::nullopt;
    }
    r = std::from_chars(r.ptr + 1, end, out.total);
    if (r.ec != std::errc{} || out.total <= 0 || out.step <= 0 || out.step > out.total) {
        return std::nullopt;
    }
    p = r.ptr;
    while (p < end && *p == ' ') {
        ++p;
    }
    out.package.assign(p, end);
    return out;
}

class IMoonrakerAPI;
class IMoonrakerClient;

/// The notification history action a waiting firmware update carries. Tapping
/// the entry opens Settings > Updates with the install confirm up.
inline constexpr const char* kFirmwareUpdateAction = "firmware_update_install";

/// Parse one firmware updater console line (HELIX_FIRMWARE_UPDATE_CHECK_CMD
/// contract: "check: <N> package(s) waiting ..." or "check: up to date", under
/// Klipper's "// " or "echo: " respond prefix). Returns the waiting count, 0
/// for up to date, nullopt for any other line.
std::optional<int> parse_firmware_waiting_count(const std::string& raw);

/// Listens to the console from connect for the firmware updater's result, on
/// an install whose updates the firmware owns, and puts a waiting update on the
/// notification bell once per waiting count, so nobody has to open
/// Settings > Updates to learn one exists.
class FirmwareUpdateWatcher {
  public:
    static FirmwareUpdateWatcher& instance();

    /// Subscribe to console lines and ask the firmware for its last result
    /// (HELIX_FIRMWARE_UPDATE_STATUS_CMD). Idempotent; runs on every connect.
    /// Does nothing unless updates are firmware-managed and the firmware
    /// declares the status command.
    void attach(IMoonrakerClient& client, IMoonrakerAPI& api);

    /// Main thread. Feed one console line; raises the notification when a new
    /// waiting count appears. Public so tests can drive it.
    void on_console_line(const std::string& raw);

    /// The count last put on the bell (0 = none outstanding).
    int last_notified_count() const {
        return last_notified_;
    }

    /// Tests only: forget what was notified.
    void reset_for_test() {
        last_notified_ = 0;
    }

  private:
    FirmwareUpdateWatcher() = default;

    int last_notified_ = 0;
    bool action_registered_ = false;
    AsyncLifetimeGuard lifetime_;
};

} // namespace helix
