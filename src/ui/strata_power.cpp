// SPDX-License-Identifier: GPL-3.0-or-later

#include "strata_power.h"

#include "ui_emergency_stop.h"
#include "ui_modal.h"
#include "ui_toast_manager.h"

#include "app_globals.h"
#include "core/update_queue.h"
#include "i_moonraker_api.h"
#include "i_moonraker_client.h"
#include "lvgl.h"
#include "print_lifecycle_state.h"
#include "printer_state.h"

#include <spdlog/spdlog.h>

using namespace helix;

namespace {

bool job_running() {
    return job_holds_machine(get_printer_state().print_state().get_print_lifecycle());
}

void send_power_restart() {
    auto* api = get_moonraker_api();
    if (!api) {
        ToastManager::instance().show(ToastSeverity::WARNING, lv_tr("Not connected to printer"),
                                      3000);
        return;
    }
    spdlog::info("[StrataPower] Restart requested");
    // The printer is about to lose power: no "Printer Firmware Disconnected"
    // dialog for an outage the user asked for (as PowerPanel does for Off).
    EmergencyStopOverlay::instance().suppress_recovery_dialog(recovery_suppression::NORMAL);
    // Moonraker answers before it calls the switch, so a reply means the
    // request was taken; the power going off is the result.
    api->get_client().send_jsonrpc(
        "machine.strata_power.restart", nlohmann::json::object(),
        [](const nlohmann::json&) { spdlog::info("[StrataPower] Restart accepted"); },
        [](const MoonrakerError& err) {
            spdlog::warn("[StrataPower] Restart refused: {}", err.message);
            helix::ui::queue_update("StrataPower::restart_failed", []() {
                ToastManager::instance().show(ToastSeverity::WARNING,
                                              lv_tr("The power switch did not take the restart"),
                                              4000);
            });
        },
        0, /*silent=*/true);
    ToastManager::instance().show(ToastSeverity::INFO, lv_tr("Restarting the printer..."), 3000);
}

} // namespace

namespace helix::ui {

void query_strata_power(std::function<void(const helix::strata_power::Info&)> done) {
    auto* api = get_moonraker_api();
    if (!api) {
        done(helix::strata_power::Info{});
        return;
    }
    // silent: a printer without strata_power answers "method not found", which
    // only means there is no Restart to offer.
    api->get_client().send_jsonrpc(
        "machine.strata_power.info", nlohmann::json::object(),
        [done](const nlohmann::json& resp) { done(helix::strata_power::parse_info(resp)); },
        [done](const MoonrakerError& err) {
            spdlog::debug("[StrataPower] No strata_power on this printer: {}", err.message);
            done(helix::strata_power::Info{});
        },
        0, /*silent=*/true);
}

void confirm_power_restart() {
    const char* message =
        job_running() ? lv_tr("A print is running. Restarting turns the printer off and stops "
                              "the print; power-loss recovery offers to resume it when the "
                              "printer is back on.")
                      : lv_tr("The printer turns off and comes back on by itself.");
    modal_confirm(lv_tr("Restart Printer"), message, ModalSeverity::Warning, lv_tr("Restart"),
                  [] { send_power_restart(); });
}

void confirm_printer_power_off(std::function<void()> on_confirm, std::function<void()> on_cancel) {
    ConfirmOptions options;
    options.on_cancel = on_cancel;
    options.on_dismiss = on_cancel;
    modal_confirm(
        lv_tr("Power Off During Print?"),
        lv_tr("A print is running. Turning the printer off stops the print; "
              "power-loss recovery offers to resume it when the printer is back on."),
        ModalSeverity::Warning, lv_tr("Power Off"), [on_confirm] { on_confirm(); }, options);
}

} // namespace helix::ui
