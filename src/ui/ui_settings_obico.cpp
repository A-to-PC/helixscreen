// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui_settings_obico.h"

#include "ui_callback_helpers.h"
#include "ui_modal.h"

#include "app_globals.h"
#include "gcode_response_lines.h"
#include "i_moonraker_api.h"
#include "i_moonraker_client.h"
#include "lvgl.h"

#include <spdlog/fmt/fmt.h>
#include <spdlog/spdlog.h>

namespace helix::settings {

namespace {
/// One registration per process: a single lazy_global instance exists and
/// subscribe_console() guards re-registration.
constexpr const char* kConsoleHandler = "ObicoSettingsOverlay::console";
} // namespace

ObicoSettingsOverlay::~ObicoSettingsOverlay() {
    unsubscribe_console();
    deinit_subjects_base(subjects_);
}

void ObicoSettingsOverlay::init_subjects() {
    init_subjects_guarded([this]() {
        UI_MANAGED_SUBJECT_STRING(status_subject_, status_buf_, "", "obico_status", subjects_);
        UI_MANAGED_SUBJECT_STRING(message_subject_, message_buf_, "", "obico_message", subjects_);
        UI_MANAGED_SUBJECT_STRING(server_subject_, server_buf_, "", "obico_server", subjects_);
        UI_MANAGED_SUBJECT_STRING(code_subject_, code_buf_, "", "obico_code", subjects_);
        UI_MANAGED_SUBJECT_INT(linked_subject_, 0, "obico_linked", subjects_);
        UI_MANAGED_SUBJECT_INT(busy_subject_, 0, "obico_busy", subjects_);
    });
}

void ObicoSettingsOverlay::register_callbacks() {
    register_xml_callbacks({
        {"on_obico_link_clicked", [](lv_event_t*) { get_obico_settings_overlay().send_link(); }},
        {"on_obico_unlink_clicked",
         [](lv_event_t*) {
             helix::ui::ConfirmOptions options;
             options.owner_token = get_obico_settings_overlay().object_lifetime_.token();
             helix::ui::modal_confirm(
                 lv_tr("Unlink Obico?"),
                 lv_tr("The printer stops reporting to the Obico server until it is linked "
                       "again with a new code."),
                 ModalSeverity::Warning, lv_tr("Unlink"),
                 [] { get_obico_settings_overlay().send_unlink(); }, std::move(options));
         }},
    });
}

void ObicoSettingsOverlay::on_activate() {
    OverlayBase::on_activate();
    set_message("");
    send_status();
}

void ObicoSettingsOverlay::set_message(const std::string& text) {
    lv_subject_copy_string(&message_subject_, text.c_str());
}

void ObicoSettingsOverlay::set_status(const std::string& text) {
    lv_subject_copy_string(&status_subject_, text.c_str());
}

void ObicoSettingsOverlay::send_status() {
    set_status(lv_tr("Checking..."));
    send(obico_status_cmd(), "status");
}

void ObicoSettingsOverlay::send_link() {
    if (lv_subject_get_int(&busy_subject_) != 0) {
        return;
    }
    const auto server = helix::obico::sendable_server(lv_subject_get_string(&server_subject_));
    if (!server) {
        set_message(lv_tr("Enter the Obico server's address, for example 192.168.1.20:3334"));
        return;
    }
    const auto code = helix::obico::sendable_code(lv_subject_get_string(&code_subject_));
    if (!code) {
        set_message(lv_tr("Enter the 6-digit code Obico shows"));
        return;
    }
    lv_subject_set_int(&busy_subject_, 1);
    set_message(lv_tr("Linking..."));
    send(fmt::format("{} SERVER={} CODE={}", obico_link_cmd(), *server, *code), "link");
}

void ObicoSettingsOverlay::send_unlink() {
    if (lv_subject_get_int(&busy_subject_) != 0) {
        return;
    }
    lv_subject_set_int(&busy_subject_, 1);
    set_message("");
    send(obico_unlink_cmd(), "unlink");
}

void ObicoSettingsOverlay::send(const std::string& cmd, const char* tag) {
    auto* api = get_moonraker_api();
    if (cmd.empty() || !api) {
        lv_subject_set_int(&busy_subject_, 0);
        set_status(lv_tr("Not available"));
        return;
    }
    subscribe_console();
    spdlog::info("[ObicoSettings] Sending {} command", tag);
    // The console lines carry the outcome; on_error covers a send the printer
    // refused outright (klippy down, shutdown state).
    api->execute_gcode(cmd, object_lifetime_.bg_cb("ObicoSettings::cmd_ok", [] {}),
                       object_lifetime_.bg_cb("ObicoSettings::cmd_err",
                                              [this](const MoonrakerError& err) {
                                                  lv_subject_set_int(&busy_subject_, 0);
                                                  set_message(err.message);
                                              }),
                       IMoonrakerAPI::kMacroTimeoutMs);
}

void ObicoSettingsOverlay::on_console_line(const std::string& raw) {
    const auto line = helix::obico::parse_link_line(raw);
    if (!line) {
        return;
    }
    using Kind = helix::obico::LinkLine::Kind;
    switch (line->kind) {
    case Kind::Linking:
        set_status(fmt::format(fmt::runtime(lv_tr("Linking to {}")), line->server));
        return;
    case Kind::Linked:
        lv_subject_set_int(&linked_subject_, 1);
        lv_subject_set_int(&busy_subject_, 0);
        set_status(fmt::format(fmt::runtime(lv_tr("Linked to {}")), line->server));
        set_message("");
        lv_subject_copy_string(&code_subject_, "");
        return;
    case Kind::NotLinked:
        lv_subject_set_int(&linked_subject_, 0);
        lv_subject_set_int(&busy_subject_, 0);
        set_status(lv_tr("Not linked"));
        set_message("");
        // Offer the last server again, so relinking needs only a new code.
        if (!line->server.empty() && server_buf_[0] == '\0') {
            lv_subject_copy_string(&server_subject_, line->server.c_str());
        }
        return;
    case Kind::Failed:
        lv_subject_set_int(&busy_subject_, 0);
        set_message(line->reason);
        if (lv_subject_get_int(&linked_subject_) == 0) {
            set_status(lv_tr("Not linked"));
        }
        return;
    }
}

void ObicoSettingsOverlay::subscribe_console() {
    if (console_subscribed_) {
        return;
    }
    auto* client = get_moonraker_client();
    if (!client) {
        return;
    }
    // WS thread -> bg_cb copies the frame and queues the body to the main thread.
    client->register_method_callback(
        "notify_gcode_response", kConsoleHandler,
        object_lifetime_.bg_cb("ObicoSettings::console", [this](const nlohmann::json& msg) {
            helix::for_each_gcode_response_line(
                msg, [this](const std::string& line) { on_console_line(line); });
        }));
    console_subscribed_ = true;
}

void ObicoSettingsOverlay::unsubscribe_console() {
    if (!console_subscribed_) {
        return;
    }
    if (auto* client = get_moonraker_client()) {
        client->unregister_method_callback("notify_gcode_response", kConsoleHandler);
    }
    console_subscribed_ = false;
}

} // namespace helix::settings
