// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

#include "system/firmware_info.h"

#include "core/text_io.h"

#include <spdlog/spdlog.h>

#include <cstdlib>

namespace helix::firmware_info {

namespace {

// A firmware info file is a handful of short lines; anything bigger is not one.
constexpr size_t kMaxFileBytes = 4096;

std::string_view unquote(std::string_view v) {
    if (v.size() >= 2 && (v.front() == '"' || v.front() == '\'') && v.back() == v.front()) {
        return v.substr(1, v.size() - 2);
    }
    return v;
}

std::string resolve(std::string_view path, std::string_view base_dir) {
    if (path.empty() || path.front() == '/' || base_dir.empty()) {
        return std::string(path);
    }
    std::string out(base_dir);
    if (out.back() != '/') {
        out += '/';
    }
    out += path;
    return out;
}

void drop_if_missing(std::string& path, const char* key) {
    if (!path.empty() && !text_io::file_size(path).has_value()) {
        spdlog::warn("[FirmwareInfo] {} image not found: {}", key, path);
        path.clear();
    }
}

} // namespace

FirmwareInfo parse(std::string_view text, std::string_view base_dir) {
    FirmwareInfo info;
    for (std::string_view raw : text_io::lines(text)) {
        const std::string_view line = text_io::trim(raw);
        if (line.empty() || line.front() == '#') {
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string_view::npos) {
            continue;
        }
        const std::string key = text_io::to_lower(text_io::trim(line.substr(0, eq)));
        const std::string_view value = text_io::utf8_prefix(
            unquote(text_io::trim(line.substr(eq + 1))), kMaxValueBytes);

        if (key == "name") {
            info.name = value;
        } else if (key == "version") {
            info.version = value;
        } else if (key == "build") {
            info.build = value;
        } else if (key == "maker") {
            info.maker = value;
        } else if (key == "url") {
            info.url = value;
        } else if (key == "logo") {
            info.logo = resolve(value, base_dir);
        } else if (key == "tag") {
            info.tag = resolve(value, base_dir);
        }
    }
    return info;
}

const FirmwareInfo& current() {
    static const FirmwareInfo cached = [] {
        const char* env = std::getenv("HELIX_FIRMWARE_INFO_FILE");
        const std::string path = env ? std::string(text_io::trim(env)) : std::string();
        if (path.empty()) {
            return FirmwareInfo{};
        }
        const auto text = text_io::read_file(path, kMaxFileBytes);
        if (!text) {
            spdlog::warn("[FirmwareInfo] Cannot read {}", path);
            return FirmwareInfo{};
        }
        const size_t slash = path.rfind('/');
        const std::string_view base_dir = slash == std::string::npos
                                              ? std::string_view()
                                              : std::string_view(path).substr(0, slash == 0 ? 1 : slash);
        FirmwareInfo info = parse(*text, base_dir);
        if (!info.available()) {
            spdlog::warn("[FirmwareInfo] {} names no firmware (no name= line)", path);
            return FirmwareInfo{};
        }
        drop_if_missing(info.logo, "logo");
        drop_if_missing(info.tag, "tag");
        spdlog::info("[FirmwareInfo] {} {}", info.name, info.version);
        return info;
    }();
    return cached;
}

} // namespace helix::firmware_info
