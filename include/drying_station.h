// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <string>
#include <vector>

#include "hv/json.hpp"

namespace helix {
class PrinterDiscovery;
} // namespace helix

/**
 * @file drying_station.h
 * @brief Standalone filament drying stations driven through Klipper.
 *
 * A drying station is a two-chamber filament dryer that sits beside the printer
 * and is attached to it, so Klipper reports it as a status object and drives it
 * through G-code commands. It can be plugged in and unplugged while the printer
 * is connected, so whether one is there is a live reading, not a discovery fact.
 *
 * This is the one module that knows which firmwares publish such a station,
 * what their status object is called, how its fields are spelled and which
 * commands drive it. Generic code (PrinterState, the subscription builder, the
 * panel) asks the questions below and never names a firmware.
 */
namespace helix::drying_station {

/// What a chamber is doing.
enum class RunState { Idle = 0, Drying = 1, Paused = 2, Unknown = 3 };

/// Which chambers a command addresses.
enum class Target { A, B, Both };

/// A drying program the station offers: its default temperature and length,
/// and the hottest it may be set to.
struct Preset {
    std::string name;
    int temp_c = 0;
    int minutes = 0;
    int max_temp_c = 0;
};

/// One chamber's reading.
struct Chamber {
    RunState state = RunState::Unknown;
    /// A keep-dry hold rather than a drying run ("none", "keep_dry", "drying").
    std::string run_type;
    int humidity_pct = 0;
    /// The station's own temperature reading, in whole degrees C.
    int temperature_c = 0;
    int remaining_min = 0;
    bool keep_dry = false;
    int lifetime_minutes = 0;
    /// Failed parts: "humidity_sensor", "temperature_sensor", "heater", "fan".
    std::vector<std::string> faults;
    /// Material of the running program; empty when it was not started from here.
    std::string material;
    int target_c = 0;
};

/// Everything the station reports.
struct Status {
    bool connected = false;
    bool in_bootloader = false;
    std::string version;
    std::string version_full;
    /// The firmware the printer holds and can install on the station.
    std::string firmware_version;
    bool update_available = false;
    bool updating = false;
    int update_progress = 0;
    std::string update_message;
    bool screen_fault = false;
    std::string last_error;
    /// The tune the station plays when a drying run finishes. One setting for
    /// the whole station. Unknown (null) until the station's settings are read.
    bool sound_known = false;
    bool sound = false;
    std::array<Chamber, 2> chambers{};
    std::vector<Preset> presets;
};

/// Lowest drying temperature a station accepts, degrees C.
inline constexpr int kMinTempC = 45;
/// Shortest and longest drying run a station accepts, minutes.
inline constexpr int kMinMinutes = 60;
inline constexpr int kMaxMinutes = 2880;

/// True when this printer's firmware publishes a drying station object. Says
/// nothing about whether a station is plugged in right now: Status::connected.
[[nodiscard]] bool firmware_reports_drying_station(const PrinterDiscovery& hw);

/// Status objects to subscribe, as a Moonraker `objects` map, for the
/// subscription builder. Empty when the firmware publishes no station.
[[nodiscard]] nlohmann::json required_status_objects(const PrinterDiscovery& hw);

/// The station's object inside a Moonraker status frame, or nullptr when the
/// frame does not mention it (or the firmware publishes no station).
[[nodiscard]] const nlohmann::json* find_status(const PrinterDiscovery& hw,
                                                const nlohmann::json& status);

/// Fold one status object (a full snapshot or a delta) into @p status. Fields
/// the object does not carry keep their last value, since Moonraker sends only
/// what changed. A chamber object replaces that chamber's fields it names.
/// Returns false when @p object is not an object and nothing was read.
bool apply_status(Status& status, const nlohmann::json& object);

/// The temperature a run of @p preset may be given: kMinTempC up to the
/// preset's own ceiling (its default temperature when it reports none).
[[nodiscard]] int clamp_temp(const Preset& preset, int temp_c);

/// A run length the station accepts, kMinMinutes..kMaxMinutes.
[[nodiscard]] int clamp_minutes(int minutes);

/// "A", "B" or "AB".
[[nodiscard]] const char* target_name(Target target);

/// Start @p preset_name on @p target at @p temp_c for @p minutes (both clamped
/// by the caller). Empty when the preset name cannot be sent safely as a
/// G-code parameter.
[[nodiscard]] std::string start_gcode(Target target, const std::string& preset_name, int temp_c,
                                      int minutes);
[[nodiscard]] std::string pause_gcode(Target target);
[[nodiscard]] std::string resume_gcode(Target target);
[[nodiscard]] std::string stop_gcode(Target target);
[[nodiscard]] std::string keep_dry_gcode(Target target, bool enable);
/// Install the printer's copy of the station firmware. The firmware refuses it
/// while printing, while a chamber runs, or when the station is current.
[[nodiscard]] std::string firmware_update_gcode();
/// Turn the station's finish tune on or off. The firmware writes the setting
/// and reads it back, and answers with an error when that fails.
[[nodiscard]] std::string sound_gcode(bool enable);

} // namespace helix::drying_station
