// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

// What the firmware HelixScreen runs on says about itself, for Settings >
// Help & About > About Firmware.
//
// A firmware that wants the screen names a key=value file in
// HELIX_FIRMWARE_INFO_FILE. With the variable unset, current() is empty and the
// About Firmware row stays hidden, so a firmware that ships nothing sees no
// change.
//
//   name=Example Firmware
//   version=1.2.0
//   build=20261216a
//   maker=Example Maker
//   url=https://example.com
//   logo=branding/logo.bin      relative paths resolve against the file's folder
//   tag=branding/tag.bin
//
// Blank lines and lines starting with '#' are skipped, a value may be wrapped in
// single or double quotes, and unknown keys are ignored.

#pragma once

#include <string>
#include <string_view>

namespace helix::firmware_info {

struct FirmwareInfo {
    std::string name;
    std::string version;
    std::string build;
    std::string maker;
    std::string url;
    std::string logo; ///< absolute filesystem path, or empty
    std::string tag;  ///< absolute filesystem path, or empty

    /// A file with no name describes nothing worth a screen.
    bool available() const {
        return !name.empty();
    }
};

/// Longest value kept per key, in bytes, cut on a UTF-8 boundary.
inline constexpr size_t kMaxValueBytes = 200;

/// Pure: parse the file's text. @p base_dir is the folder relative image paths
/// resolve against; empty leaves them as written. Does not touch the filesystem.
FirmwareInfo parse(std::string_view text, std::string_view base_dir);

/// The file named by HELIX_FIRMWARE_INFO_FILE, read and parsed once and cached.
/// An image path whose file does not exist is dropped here, so the screen never
/// shows a broken image. Empty when the variable is unset, the file is
/// unreadable or it names no firmware.
const FirmwareInfo& current();

} // namespace helix::firmware_info
