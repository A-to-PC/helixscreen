// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

#include "drying_station.h"

#include "i_moonraker_api.h"
#include "json_utils.h"
#include "printer_discovery.h"

#include <spdlog/fmt/fmt.h>

#include <algorithm>

namespace helix::drying_station {
namespace {

/// One firmware that publishes a drying station.
struct Provider {
    const char* name;
    /// Status object carrying the station's whole reading.
    const char* status_object;
    /// Command prefix: <prefix>_DRY, _PAUSE, _RESUME, _STOP, _KEEP_DRY,
    /// _FIRMWARE_UPDATE.
    const char* command_prefix;
};

// Strata on the FlashForge Creator 5 Pro drives the FlashForge VDS through its
// ff_vds Klipper module.
constexpr Provider kProviders[] = {
    {"Strata VDS", "ff_vds", "VDS"},
};

/// The provider generic code talks to. Commands carry no printer argument, so
/// they come from the only row; a second row needs the caller to pass which.
constexpr const Provider& command_provider() {
    return kProviders[0];
}

const Provider* provider_for(const PrinterDiscovery& hw) {
    const auto& objects = hw.printer_objects();
    for (const auto& p : kProviders) {
        if (std::find(objects.begin(), objects.end(), p.status_object) != objects.end()) {
            return &p;
        }
    }
    return nullptr;
}

RunState parse_run_state(const std::string& s) {
    if (s == "idle") {
        return RunState::Idle;
    }
    if (s == "drying") {
        return RunState::Drying;
    }
    if (s == "paused") {
        return RunState::Paused;
    }
    return RunState::Unknown;
}

void read_bool(const nlohmann::json& obj, const char* key, bool& out) {
    if (auto it = obj.find(key); it != obj.end()) {
        out = json_util::as_bool(*it, out);
    }
}

void read_int(const nlohmann::json& obj, const char* key, int& out) {
    if (auto it = obj.find(key); it != obj.end() && it->is_number()) {
        out = json_util::as_int(*it, out);
    }
}

void read_string(const nlohmann::json& obj, const char* key, std::string& out) {
    if (auto it = obj.find(key); it != obj.end() && it->is_string()) {
        out = it->get<std::string>();
    }
}

void apply_chamber(Chamber& c, const nlohmann::json& obj) {
    if (!obj.is_object()) {
        return;
    }
    if (auto it = obj.find("state"); it != obj.end() && it->is_string()) {
        c.state = parse_run_state(it->get<std::string>());
    }
    read_string(obj, "run_type", c.run_type);
    read_int(obj, "humidity", c.humidity_pct);
    read_int(obj, "temperature", c.temperature_c);
    read_int(obj, "remaining", c.remaining_min);
    read_bool(obj, "keep_dry", c.keep_dry);
    read_int(obj, "lifetime_minutes", c.lifetime_minutes);
    read_string(obj, "material", c.material);
    read_int(obj, "target", c.target_c);
    if (auto it = obj.find("faults"); it != obj.end() && it->is_array()) {
        c.faults.clear();
        for (const auto& f : *it) {
            if (f.is_string()) {
                c.faults.push_back(f.get<std::string>());
            }
        }
    }
}

void apply_presets(std::vector<Preset>& out, const nlohmann::json& arr) {
    if (!arr.is_array()) {
        return;
    }
    out.clear();
    for (const auto& p : arr) {
        if (!p.is_object()) {
            continue;
        }
        Preset preset;
        read_string(p, "name", preset.name);
        read_int(p, "temp", preset.temp_c);
        read_int(p, "minutes", preset.minutes);
        read_int(p, "max", preset.max_temp_c);
        if (!preset.name.empty()) {
            out.push_back(std::move(preset));
        }
    }
}

std::string command(const char* verb, Target target) {
    return fmt::format("{}_{} CHAMBER={}", command_provider().command_prefix, verb,
                       target_name(target));
}

} // namespace

bool firmware_reports_drying_station(const PrinterDiscovery& hw) {
    return provider_for(hw) != nullptr;
}

nlohmann::json required_status_objects(const PrinterDiscovery& hw) {
    nlohmann::json objects = nlohmann::json::object();
    if (const Provider* p = provider_for(hw)) {
        // Every field is read, and the object changes only when the station
        // reports, so there is nothing to narrow.
        objects[p->status_object] = nullptr;
    }
    return objects;
}

const nlohmann::json* find_status(const PrinterDiscovery& hw, const nlohmann::json& status) {
    const Provider* p = provider_for(hw);
    if (!p || !status.is_object()) {
        return nullptr;
    }
    auto it = status.find(p->status_object);
    if (it == status.end() || !it->is_object()) {
        return nullptr;
    }
    return &(*it);
}

bool apply_status(Status& s, const nlohmann::json& obj) {
    if (!obj.is_object()) {
        return false;
    }
    read_bool(obj, "connected", s.connected);
    read_bool(obj, "in_bootloader", s.in_bootloader);
    read_string(obj, "version", s.version);
    read_string(obj, "version_full", s.version_full);
    read_string(obj, "firmware_version", s.firmware_version);
    read_bool(obj, "update_available", s.update_available);
    read_bool(obj, "updating", s.updating);
    read_int(obj, "update_progress", s.update_progress);
    s.update_progress = std::clamp(s.update_progress, 0, 100);
    read_string(obj, "update_message", s.update_message);
    read_bool(obj, "screen_fault", s.screen_fault);
    read_string(obj, "last_error", s.last_error);
    if (auto it = obj.find("sound"); it != obj.end()) {
        // null until the station's settings are read; anything else that is
        // not a boolean is ignored rather than guessed at.
        if (it->is_null()) {
            s.sound_known = false;
            s.sound = false;
        } else if (it->is_boolean()) {
            s.sound_known = true;
            s.sound = it->get<bool>();
        }
    }
    if (auto it = obj.find("chamber_a"); it != obj.end()) {
        apply_chamber(s.chambers[0], *it);
    }
    if (auto it = obj.find("chamber_b"); it != obj.end()) {
        apply_chamber(s.chambers[1], *it);
    }
    if (auto it = obj.find("presets"); it != obj.end()) {
        apply_presets(s.presets, *it);
    }
    return true;
}

int clamp_temp(const Preset& preset, int temp_c) {
    const int ceiling =
        std::max(kMinTempC, preset.max_temp_c > 0 ? preset.max_temp_c : preset.temp_c);
    return std::clamp(temp_c, kMinTempC, ceiling);
}

int clamp_minutes(int minutes) {
    return std::clamp(minutes, kMinMinutes, kMaxMinutes);
}

const char* target_name(Target target) {
    switch (target) {
    case Target::A:
        return "A";
    case Target::B:
        return "B";
    case Target::Both:
        return "AB";
    }
    return "AB";
}

std::string start_gcode(Target target, const std::string& preset_name, int temp_c, int minutes) {
    if (preset_name.empty() || !IMoonrakerAPI::is_safe_material_param(preset_name)) {
        return {};
    }
    return fmt::format("{} MATERIAL={} TEMP={} MINUTES={}", command("DRY", target),
                       IMoonrakerAPI::gcode_param_value(preset_name), temp_c, minutes);
}

std::string pause_gcode(Target target) {
    return command("PAUSE", target);
}

std::string resume_gcode(Target target) {
    return command("RESUME", target);
}

std::string stop_gcode(Target target) {
    return command("STOP", target);
}

std::string keep_dry_gcode(Target target, bool enable) {
    return fmt::format("{} ENABLE={}", command("KEEP_DRY", target), enable ? 1 : 0);
}

std::string firmware_update_gcode() {
    return fmt::format("{}_FIRMWARE_UPDATE", command_provider().command_prefix);
}

std::string sound_gcode(bool enable) {
    return fmt::format("{}_SOUND ENABLE={}", command_provider().command_prefix, enable ? 1 : 0);
}

} // namespace helix::drying_station
