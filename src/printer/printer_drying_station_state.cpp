// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

#include "printer_drying_station_state.h"

#include "ui_subject_registry.h"

#include "exception_policy.h"
#include "format_utils.h"
#include "helix/xml/scoped_subject_registry.h"
#include "translation_loader.h"

#include <spdlog/fmt/fmt.h>
#include <spdlog/spdlog.h>

namespace helix {
namespace {

using drying_station::RunState;

/// A translated format filled in. A mistranslated placeholder must never
/// abort: the unformatted translation stands in if formatting fails.
template <typename... Args> std::string tr_format(const char* tag, const Args&... args) {
    std::string out = lv_tr(tag);
    contain_exceptions("[DryingStation] format",
                       [&] { out = fmt::format(fmt::runtime(lv_tr(tag)), args...); });
    return out;
}

const char* fault_label(const std::string& fault) {
    if (fault == "humidity_sensor") {
        return lv_tr("Humidity sensor");
    }
    if (fault == "temperature_sensor") {
        return lv_tr("Temperature sensor");
    }
    if (fault == "heater") {
        return lv_tr("Heater");
    }
    if (fault == "fan") {
        return lv_tr("Fan");
    }
    return nullptr;
}

/// A keep-dry hold is not a drying run: it has no program to pause or stop
/// from the run controls, and the keep-dry switch is what ends it.
bool is_drying_run(const drying_station::Chamber& c) {
    return (c.state == RunState::Drying || c.state == RunState::Paused) && c.run_type != "keep_dry";
}

void init_int(lv_subject_t& subject, const std::string& name, SubjectManager& subjects,
              bool register_xml) {
    lv_subject_init_int(&subject, 0);
    subjects.register_subject(&subject, register_xml ? name.c_str() : nullptr);
    if (register_xml) {
        xml::register_subject_in_current_scope(name.c_str(), &subject);
    }
}

void init_string(lv_subject_t& subject, char* buf, size_t size, const char* initial,
                 const std::string& name, SubjectManager& subjects, bool register_xml) {
    lv_subject_init_string(&subject, buf, nullptr, size, initial);
    subjects.register_subject(&subject, register_xml ? name.c_str() : nullptr);
    if (register_xml) {
        xml::register_subject_in_current_scope(name.c_str(), &subject);
    }
}

} // namespace

void PrinterDryingStationState::init_subjects(bool register_xml) {
    if (subjects_initialized_) {
        return;
    }
    init_int(present_, "drying_station_present", subjects_, register_xml);
    init_int(update_available_, "drying_station_update_available", subjects_, register_xml);
    init_int(updating_, "drying_station_updating", subjects_, register_xml);
    init_int(update_progress_, "drying_station_update_progress", subjects_, register_xml);
    init_int(any_running_, "drying_station_any_running", subjects_, register_xml);
    init_int(both_idle_, "drying_station_both_idle", subjects_, register_xml);
    init_int(alert_, "drying_station_alert", subjects_, register_xml);
    init_int(sound_known_, "drying_station_sound_known", subjects_, register_xml);
    init_int(sound_, "drying_station_sound", subjects_, register_xml);
    init_string(firmware_text_, firmware_text_buf_, sizeof(firmware_text_buf_), "",
                "drying_station_firmware_text", subjects_, register_xml);
    init_string(update_text_, update_text_buf_, sizeof(update_text_buf_), "",
                "drying_station_update_text", subjects_, register_xml);
    init_string(alert_text_, alert_text_buf_, sizeof(alert_text_buf_), "",
                "drying_station_alert_text", subjects_, register_xml);

    for (int i = 0; i < kChamberCount; ++i) {
        auto& c = chambers_[static_cast<size_t>(i)];
        const std::string prefix = fmt::format("drying_station_chamber_{}_", i);
        init_int(c.state, prefix + "state", subjects_, register_xml);
        init_int(c.running, prefix + "running", subjects_, register_xml);
        init_int(c.has_job, prefix + "has_job", subjects_, register_xml);
        init_int(c.keep_dry, prefix + "keep_dry", subjects_, register_xml);
        init_int(c.fault, prefix + "fault", subjects_, register_xml);
        init_string(c.name, c.name_buf, sizeof(c.name_buf), "", prefix + "name", subjects_,
                    register_xml);
        init_string(c.state_text, c.state_text_buf, sizeof(c.state_text_buf), "",
                    prefix + "state_text", subjects_, register_xml);
        init_string(c.humidity_text, c.humidity_text_buf, sizeof(c.humidity_text_buf), "",
                    prefix + "humidity_text", subjects_, register_xml);
        init_string(c.temp_text, c.temp_text_buf, sizeof(c.temp_text_buf), "", prefix + "temp_text",
                    subjects_, register_xml);
        init_string(c.remaining_text, c.remaining_text_buf, sizeof(c.remaining_text_buf), "",
                    prefix + "remaining_text", subjects_, register_xml);
        init_string(c.job_text, c.job_text_buf, sizeof(c.job_text_buf), "", prefix + "job_text",
                    subjects_, register_xml);
        init_string(c.fault_text, c.fault_text_buf, sizeof(c.fault_text_buf), "",
                    prefix + "fault_text", subjects_, register_xml);
    }

    subjects_initialized_ = true;
    publish();
}

void PrinterDryingStationState::deinit_subjects() {
    if (!subjects_initialized_) {
        return;
    }
    subjects_.deinit_all();
    subjects_initialized_ = false;
}

void PrinterDryingStationState::apply_status(const nlohmann::json& object) {
    const bool was_connected = status_.connected;
    const std::string previous_error = status_.last_error;
    if (!drying_station::apply_status(status_, object)) {
        return;
    }
    if (was_connected != status_.connected) {
        spdlog::info("[DryingStation] Station {} (firmware '{}')",
                     status_.connected ? "connected" : "disconnected", status_.version);
    }
    if (!status_.last_error.empty() && status_.last_error != previous_error) {
        spdlog::warn("[DryingStation] Station reports: {}", status_.last_error);
    }
    publish();
}

void PrinterDryingStationState::renotify_keep_dry(int index) {
    if (!subjects_initialized_ || index < 0 || index >= kChamberCount) {
        return;
    }
    lv_subject_notify(&chambers_[static_cast<size_t>(index)].keep_dry);
}

void PrinterDryingStationState::renotify_sound() {
    if (!subjects_initialized_) {
        return;
    }
    lv_subject_notify(&sound_);
}

void PrinterDryingStationState::reset() {
    status_ = drying_station::Status{};
    publish();
}

void PrinterDryingStationState::publish() {
    if (!subjects_initialized_) {
        return;
    }
    using ui::copy_string_if_changed;
    using ui::set_int_if_changed;
    const auto& s = status_;

    set_int_if_changed(&present_, (s.connected || s.updating || s.in_bootloader) ? 1 : 0);
    set_int_if_changed(&updating_, s.updating ? 1 : 0);
    set_int_if_changed(&update_available_, (s.update_available && !s.updating) ? 1 : 0);
    set_int_if_changed(&update_progress_, s.update_progress);
    set_int_if_changed(&sound_known_, (s.connected && s.sound_known) ? 1 : 0);
    set_int_if_changed(&sound_, (s.sound_known && s.sound) ? 1 : 0);

    bool any_running = false;
    bool both_idle = s.connected;
    for (const auto& c : s.chambers) {
        any_running = any_running || c.state == RunState::Drying || c.state == RunState::Paused;
        both_idle = both_idle && c.state == RunState::Idle;
    }
    set_int_if_changed(&any_running_, any_running ? 1 : 0);
    set_int_if_changed(&both_idle_, both_idle ? 1 : 0);

    std::string firmware;
    if (!s.version.empty()) {
        firmware = tr_format(TR_NOOP("Firmware {}"), s.version);
        if (s.update_available && !s.firmware_version.empty() && s.firmware_version != s.version) {
            firmware += " \xc2\xb7 " + tr_format(TR_NOOP("{} available"), s.firmware_version);
        }
    }
    copy_string_if_changed(&firmware_text_, firmware.c_str());

    std::string update_text;
    if (s.updating) {
        update_text = s.update_message.empty()
                          ? tr_format(TR_NOOP("Updating firmware {}%"), s.update_progress)
                          : fmt::format("{} ({}%)", s.update_message, s.update_progress);
    }
    copy_string_if_changed(&update_text_, update_text.c_str());

    std::string alert;
    if (s.in_bootloader && !s.updating) {
        alert = lv_tr("The dryer is in its bootloader. Install its firmware to bring it back.");
    } else if (s.screen_fault) {
        alert = lv_tr("The dryer reports a fault with its display.");
    }
    set_int_if_changed(&alert_, alert.empty() ? 0 : 1);
    copy_string_if_changed(&alert_text_, alert.c_str());

    for (int i = 0; i < kChamberCount; ++i) {
        publish_chamber(i);
    }
}

void PrinterDryingStationState::publish_chamber(int index) {
    using ui::copy_string_if_changed;
    using ui::set_int_if_changed;
    auto& subj = chambers_[static_cast<size_t>(index)];
    const auto& c = status_.chambers[static_cast<size_t>(index)];
    const bool running = is_drying_run(c);

    set_int_if_changed(&subj.state, static_cast<int>(c.state));
    set_int_if_changed(&subj.running, running ? 1 : 0);
    set_int_if_changed(&subj.keep_dry, c.keep_dry ? 1 : 0);

    copy_string_if_changed(&subj.name,
                           tr_format(TR_NOOP("Chamber {}"), index == 0 ? "A" : "B").c_str());

    const char* state_text = lv_tr("Unknown");
    switch (c.state) {
    case RunState::Idle:
        state_text = lv_tr("Idle");
        break;
    case RunState::Drying:
        state_text = c.run_type == "keep_dry" ? lv_tr("Keeping dry") : lv_tr("Drying");
        break;
    case RunState::Paused:
        state_text = lv_tr("Paused");
        break;
    case RunState::Unknown:
        break;
    }
    copy_string_if_changed(&subj.state_text, state_text);

    const bool readable = status_.connected && c.state != RunState::Unknown;
    copy_string_if_changed(&subj.humidity_text,
                           readable ? fmt::format("{}%", c.humidity_pct).c_str() : "--");
    copy_string_if_changed(&subj.temp_text,
                           readable ? fmt::format("{}°C", c.temperature_c).c_str() : "--");
    copy_string_if_changed(
        &subj.remaining_text,
        (running && c.remaining_min > 0) ? format::duration(c.remaining_min * 60).c_str() : "--");

    std::string job;
    if (running) {
        if (!c.material.empty() && c.target_c > 0) {
            job = tr_format(TR_NOOP("{} at {}°C"), c.material, c.target_c);
        } else if (!c.material.empty()) {
            job = c.material;
        } else if (c.target_c > 0) {
            job = tr_format(TR_NOOP("Target {}°C"), c.target_c);
        }
    }
    set_int_if_changed(&subj.has_job, job.empty() ? 0 : 1);
    copy_string_if_changed(&subj.job_text, job.c_str());

    std::string faults;
    for (const auto& f : c.faults) {
        const char* label = fault_label(f);
        if (!faults.empty()) {
            faults += ", ";
        }
        faults += label ? std::string(label) : f;
    }
    set_int_if_changed(&subj.fault, faults.empty() ? 0 : 1);
    copy_string_if_changed(&subj.fault_text,
                           faults.empty() ? "" : tr_format(TR_NOOP("Fault: {}"), faults).c_str());
}

} // namespace helix
