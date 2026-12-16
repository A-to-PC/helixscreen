// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

/**
 * @file ui_settings_obico.h
 * @brief Obico settings overlay: link the printer's Obico agent to a server by code
 *
 * Opened from Settings > Connection, and only offered when the firmware declares
 * HELIX_OBICO_LINK_CMD / _UNLINK_CMD / _STATUS_CMD. The firmware owns the link;
 * this screen sends its commands and shows what the "obico: ..." console lines
 * report (system/obico_link.h).
 *
 * @pattern Overlay (lazy init)
 * @threading Main thread only; console lines arrive via bg_cb
 */

#pragma once

#include "core/static_panel_registry.h"
#include "overlay_base.h"
#include "system/obico_link.h"

#include <string>

namespace helix::settings {

class ObicoSettingsOverlay : public OverlayBase {
  public:
    const char* get_name() const override {
        return "Obico";
    }
    const char* xml_component() const override {
        return "settings_obico_overlay";
    }

    ~ObicoSettingsOverlay() override;

    void init_subjects() override;
    void register_callbacks() override;
    void on_activate() override;

    /// Apply one console line; anything that is not an obico status line is ignored.
    void on_console_line(const std::string& raw);

  private:
    void send_status();
    void send_link();
    void send_unlink();
    void send(const std::string& cmd, const char* tag);
    void subscribe_console();
    void unsubscribe_console();
    void set_message(const std::string& text);
    void set_status(const std::string& text);

    SubjectManager subjects_;
    lv_subject_t status_subject_{};
    char status_buf_[160] = {};
    lv_subject_t message_subject_{};
    char message_buf_[256] = {};
    lv_subject_t server_subject_{};
    char server_buf_[160] = {};
    lv_subject_t code_subject_{};
    char code_buf_[16] = {};
    lv_subject_t linked_subject_{};
    lv_subject_t busy_subject_{};

    bool console_subscribed_ = false;
};

inline ObicoSettingsOverlay& get_obico_settings_overlay() {
    return lazy_global<ObicoSettingsOverlay>("ObicoSettingsOverlay");
}

} // namespace helix::settings
