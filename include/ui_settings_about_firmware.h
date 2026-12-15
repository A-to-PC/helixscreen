// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

/**
 * @file ui_settings_about_firmware.h
 * @brief About Firmware overlay - what the firmware under HelixScreen says about itself
 *
 * Shows the name, version, build, maker and link from the file named by
 * HELIX_FIRMWARE_INFO_FILE (helix::firmware_info), plus the firmware's own logo
 * and tag images when it ships them. The Help & About row that opens it is
 * hidden when no such file is configured.
 *
 * @pattern Overlay (lazy init)
 * @threading Main thread only
 *
 * @see AboutSettingsOverlay for HelixScreen's own About screen
 */

#pragma once

#include "core/static_panel_registry.h"
#include "lvgl/lvgl.h"
#include "overlay_base.h"
#include "subject_managed_panel.h"

namespace helix::settings {

class AboutFirmwareOverlay : public OverlayBase {
  public:
    void init_subjects() override;

    const char* get_name() const override {
        return "About Firmware";
    }
    const char* xml_component() const override {
        return "about_firmware_overlay";
    }

  private:
    SubjectManager subjects_;

    lv_subject_t name_subject_{};
    lv_subject_t version_subject_{};
    lv_subject_t build_subject_{};
    lv_subject_t maker_subject_{};
    lv_subject_t url_subject_{};
    lv_subject_t logo_src_subject_{};
    lv_subject_t tag_src_subject_{};
    lv_subject_t has_logo_subject_{};
    lv_subject_t has_tag_subject_{};

    // kMaxValueBytes (200) + NUL, and "A:" + a path for the image sources
    char name_buf_[208];
    char version_buf_[208];
    char build_buf_[208];
    char maker_buf_[208];
    char url_buf_[208];
    char logo_src_buf_[512];
    char tag_src_buf_[512];
};

inline AboutFirmwareOverlay& get_about_firmware_overlay() {
    return lazy_global<AboutFirmwareOverlay>("AboutFirmwareOverlay");
}

} // namespace helix::settings
