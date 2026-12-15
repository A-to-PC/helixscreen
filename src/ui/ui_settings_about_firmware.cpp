// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

/**
 * @file ui_settings_about_firmware.cpp
 * @brief Implementation of AboutFirmwareOverlay
 */

#include "ui_settings_about_firmware.h"

#include "system/firmware_info.h"

#include <string>

namespace helix::settings {

namespace {

// An image subject carries an LVGL source: the filesystem driver's letter, then
// the absolute path. Empty when the firmware ships no image.
std::string image_src(const std::string& path) {
    return path.empty() ? std::string() : "A:" + path;
}

const char* or_dash(const std::string& value) {
    return value.empty() ? "\xe2\x80\x94" : value.c_str();
}

} // namespace

void AboutFirmwareOverlay::init_subjects() {
    init_subjects_guarded([this]() {
        const auto& info = helix::firmware_info::current();
        const std::string logo = image_src(info.logo);
        const std::string tag = image_src(info.tag);

        UI_MANAGED_SUBJECT_STRING(name_subject_, name_buf_, or_dash(info.name),
                                  "firmware_info_name", subjects_);
        UI_MANAGED_SUBJECT_STRING(version_subject_, version_buf_, or_dash(info.version),
                                  "firmware_info_version", subjects_);
        UI_MANAGED_SUBJECT_STRING(build_subject_, build_buf_, or_dash(info.build),
                                  "firmware_info_build", subjects_);
        UI_MANAGED_SUBJECT_STRING(maker_subject_, maker_buf_, or_dash(info.maker),
                                  "firmware_info_maker", subjects_);
        UI_MANAGED_SUBJECT_STRING(url_subject_, url_buf_, or_dash(info.url), "firmware_info_url",
                                  subjects_);
        UI_MANAGED_SUBJECT_STRING(logo_src_subject_, logo_src_buf_, logo.c_str(),
                                  "firmware_info_logo_src", subjects_);
        UI_MANAGED_SUBJECT_STRING(tag_src_subject_, tag_src_buf_, tag.c_str(),
                                  "firmware_info_tag_src", subjects_);
        UI_MANAGED_SUBJECT_INT(has_logo_subject_, logo.empty() ? 0 : 1, "firmware_info_has_logo",
                               subjects_);
        UI_MANAGED_SUBJECT_INT(has_tag_subject_, tag.empty() ? 0 : 1, "firmware_info_has_tag",
                               subjects_);
    });
}

} // namespace helix::settings
