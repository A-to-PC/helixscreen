// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

#include "system/firmware_update_watcher.h"

#include "ui_nav.h"
#include "ui_notification.h"
#include "ui_panel_notification_history.h"
#include "ui_panel_settings.h"
#include "ui_settings_updates.h"

#include "app_globals.h"
#include "core/text_io.h"
#include "gcode_response_lines.h"
#include "i_moonraker_api.h"
#include "i_moonraker_client.h"
#include "lvgl.h"
#include "replace_method_callback.h"

#include <spdlog/fmt/fmt.h>
#include <spdlog/spdlog.h>

#include <charconv>

namespace helix {

namespace {
constexpr const char* kConsoleMethod = "notify_gcode_response";
constexpr const char* kConsoleHandler = "firmware_update_watcher";
constexpr const char* kCheckPrefix = "check:";
constexpr const char* kUpToDate = "up to date";

/// The line with Klipper's respond prefix removed.
std::string strip_respond_prefix(const std::string& raw) {
    if (raw.rfind("// ", 0) == 0) {
        return raw.substr(3);
    }
    if (raw.rfind("echo: ", 0) == 0) {
        return raw.substr(6);
    }
    return raw;
}
} // namespace

std::optional<int> parse_firmware_waiting_count(const std::string& raw) {
    const std::string line = strip_respond_prefix(raw);
    if (line.rfind(kCheckPrefix, 0) != 0) {
        return std::nullopt;
    }
    const std::string status(helix::text_io::trim(line.substr(std::char_traits<char>::length(kCheckPrefix))));
    if (status.rfind(kUpToDate, 0) == 0) {
        return 0;
    }
    // "<N> package(s) waiting ..." -- the count leads, and nothing else is a count.
    int count = 0;
    const char* first = status.data();
    const char* last = status.data() + status.size();
    const auto parsed = std::from_chars(first, last, count);
    if (parsed.ec != std::errc{} || parsed.ptr == first || count <= 0) {
        return std::nullopt;
    }
    if (status.find("waiting", static_cast<std::size_t>(parsed.ptr - first)) == std::string::npos) {
        return std::nullopt;
    }
    return count;
}

FirmwareUpdateWatcher& FirmwareUpdateWatcher::instance() {
    static FirmwareUpdateWatcher watcher;
    return watcher;
}

void FirmwareUpdateWatcher::attach(IMoonrakerClient& client, IMoonrakerAPI& api) {
    const std::string& status_cmd = firmware_update_status_cmd();
    if (!updates_externally_managed() || status_cmd.empty()) {
        return;
    }

    if (!action_registered_) {
        // Tapping the bell entry: the Updates screen, with the same install
        // confirm its own Install row raises, so the progress lines land in
        // front of the person who asked for them.
        helix::ui::set_notification_action_handler(kFirmwareUpdateAction, [](const std::string&) {
            auto& overlay = settings::get_updates_settings_overlay();
            overlay.show(lv_display_get_screen_active(nullptr));
            overlay.confirm_firmware_install();
        });
        action_registered_ = true;
    }

    // WS thread -> bg_cb copies the frame and runs the body on the main thread.
    replace_method_callback(client, kConsoleMethod, kConsoleHandler,
                            lifetime_.bg_cb("FirmwareUpdateWatcher::console",
                                            [this](const nlohmann::json& msg) {
                                                helix::for_each_gcode_response_line(
                                                    msg, [this](const std::string& line) {
                                                        on_console_line(line);
                                                    });
                                            }));

    // The twice-daily check may have found something before this screen was up
    // to hear it; the status command repeats its last result without touching
    // the network. Nothing to show the user when it fails: the bell is a bonus
    // over Settings > Updates, which still works.
    spdlog::info("[FirmwareUpdateWatcher] Asking the firmware for its last update check: {}",
                 status_cmd);
    api.execute_gcode(
        status_cmd, [] {},
        [](const MoonrakerError& err) {
            spdlog::debug("[FirmwareUpdateWatcher] Status query failed: {}", err.message);
        },
        0, false, nullptr, /*caller_surfaces_errors=*/false);
}

void FirmwareUpdateWatcher::on_console_line(const std::string& raw) {
    // Installed: whatever waits next is news again, even at the same count.
    if (strip_respond_prefix(raw).rfind("install: done", 0) == 0) {
        last_notified_ = 0;
        return;
    }
    const auto count = parse_firmware_waiting_count(raw);
    if (!count) {
        return;
    }
    if (*count == 0) {
        last_notified_ = 0;
        return;
    }
    // Settings > Updates shows the waiting count without anyone pressing Check.
    const std::string line = strip_respond_prefix(raw);
    get_global_settings_panel().set_firmware_update_status(
        false, std::string(helix::text_io::trim(line.substr(std::char_traits<char>::length(kCheckPrefix))))
                   .c_str());
    if (*count == last_notified_) {
        return; // already on the bell
    }
    last_notified_ = *count;
    spdlog::info("[FirmwareUpdateWatcher] {} firmware package(s) waiting, notifying", *count);
    const std::string msg =
        *count == 1 ? std::string(lv_tr("1 update is waiting. Tap to install."))
                    : fmt::format(lv_tr("{} updates are waiting. Tap to install."), *count);
    ui_notification_info_with_action(lv_tr("Firmware Update"), msg.c_str(),
                                     kFirmwareUpdateAction);
}

} // namespace helix
