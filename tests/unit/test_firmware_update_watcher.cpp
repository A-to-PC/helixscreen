// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui_notification_history.h"

#include "../lvgl_test_fixture.h"
#include "system/firmware_update_watcher.h"

#include <cstring>

#include "../catch_amalgamated.hpp"

using helix::FirmwareUpdateWatcher;
using helix::kFirmwareUpdateAction;
using helix::parse_firmware_waiting_count;

namespace {
int firmware_update_entries() {
    int n = 0;
    for (const auto& e : NotificationHistory::instance().get_all()) {
        if (std::strcmp(e.action, kFirmwareUpdateAction) == 0) {
            ++n;
        }
    }
    return n;
}
} // namespace

TEST_CASE("the updater's waiting line gives the count", "[firmware_update]") {
    CHECK(parse_firmware_waiting_count("// check: 6 package(s) waiting -- UPDATE_FIRMWARE "
                                       "installs them") == 6);
    CHECK(parse_firmware_waiting_count("echo: check: 1 package(s) waiting") == 1);
    CHECK(parse_firmware_waiting_count("check: 12 package(s) waiting") == 12);
}

TEST_CASE("up to date reads as zero waiting", "[firmware_update]") {
    CHECK(parse_firmware_waiting_count("// check: up to date") == 0);
}

TEST_CASE("other updater and console lines are not a count", "[firmware_update]") {
    CHECK_FALSE(parse_firmware_waiting_count("// check: polling the feed").has_value());
    CHECK_FALSE(parse_firmware_waiting_count(
                    "// check: release notes: github.com/A-to-PC/no-purge-firmware/releases")
                    .has_value());
    CHECK_FALSE(parse_firmware_waiting_count("// check: feed unreachable -- staying on what is "
                                             "installed")
                    .has_value());
    CHECK_FALSE(parse_firmware_waiting_count("// install: 6 package(s) waiting").has_value());
    CHECK_FALSE(parse_firmware_waiting_count("// check: 0 package(s) waiting").has_value());
    CHECK_FALSE(parse_firmware_waiting_count("// autocheck: on").has_value());
    CHECK_FALSE(parse_firmware_waiting_count("ok").has_value());
}

TEST_CASE("an install progress line gives the step, total and package", "[firmware_update]") {
    const auto s = helix::parse_firmware_install_step("progress 3/6 anvil-klipper-config");
    REQUIRE(s.has_value());
    CHECK(s->step == 3);
    CHECK(s->total == 6);
    CHECK(s->package == "anvil-klipper-config");
    CHECK(s->percent() == 50);
    CHECK(helix::parse_firmware_install_step("progress 6/6 anvil-moonraker")->percent() == 100);
    CHECK(helix::parse_firmware_install_step("progress 1/3 anvil-core")->percent() == 33);
}

TEST_CASE("other install lines are not a progress step", "[firmware_update]") {
    CHECK_FALSE(helix::parse_firmware_install_step("apk upgrade").has_value());
    CHECK_FALSE(helix::parse_firmware_install_step("done -- power cycle the printer to finish")
                    .has_value());
    CHECK_FALSE(helix::parse_firmware_install_step("progress 7/6 anvil-core").has_value());
    CHECK_FALSE(helix::parse_firmware_install_step("progress 0/6 anvil-core").has_value());
    CHECK_FALSE(helix::parse_firmware_install_step("progress 3 anvil-core").has_value());
    CHECK_FALSE(helix::parse_firmware_install_step("progress x/6 anvil-core").has_value());
}

TEST_CASE_METHOD(LVGLTestFixture, "a waiting update lands on the bell once per count",
                 "[firmware_update]") {
    auto& watcher = FirmwareUpdateWatcher::instance();
    watcher.reset_for_test();
    NotificationHistory::instance().clear();

    watcher.on_console_line("// check: 6 package(s) waiting -- UPDATE_FIRMWARE installs them");
    CHECK(firmware_update_entries() == 1);
    CHECK(watcher.last_notified_count() == 6);

    // The same result again (the twice-daily timer, or a reconnect) adds nothing.
    watcher.on_console_line("// check: 6 package(s) waiting -- UPDATE_FIRMWARE installs them");
    CHECK(firmware_update_entries() == 1);

    // A new release on top of the waiting ones is news.
    watcher.on_console_line("// check: 7 package(s) waiting -- UPDATE_FIRMWARE installs them");
    CHECK(firmware_update_entries() == 2);

    // Installed: the next waiting set notifies again, even at the same count.
    watcher.on_console_line("// check: up to date");
    CHECK(watcher.last_notified_count() == 0);
    watcher.on_console_line("// check: 7 package(s) waiting -- UPDATE_FIRMWARE installs them");
    CHECK(firmware_update_entries() == 3);

    // Lines that are not a result change nothing.
    watcher.on_console_line("// check: polling the feed");
    CHECK(firmware_update_entries() == 3);

    // An install finishing clears it too, without waiting for the next check.
    watcher.on_console_line("// install: done -- power cycle the printer to finish");
    CHECK(watcher.last_notified_count() == 0);
    watcher.on_console_line("// check: 7 package(s) waiting -- UPDATE_FIRMWARE installs them");
    CHECK(firmware_update_entries() == 4);

    NotificationHistory::instance().clear();
    watcher.reset_for_test();
}
