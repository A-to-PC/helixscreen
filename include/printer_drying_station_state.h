// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "drying_station.h"
#include "subject_managed_panel.h"

#include <array>
#include <lvgl.h>
#include <string>

#include "hv/json.hpp"

namespace helix {

/**
 * @brief The attached filament drying station's reading, as subjects.
 *
 * Holds the last full Status folded from the station's status frames (see
 * drying_station.h) and publishes what the navigation bar and the drying
 * station panel bind. Chamber subjects are indexed 0 (A) and 1 (B), named
 * drying_station_chamber_<i>_<field> so one XML <repeat> builds both cards.
 *
 * @threading Main thread only: every setter writes LVGL subjects.
 */
class PrinterDryingStationState {
  public:
    static constexpr int kChamberCount = 2;

    PrinterDryingStationState() = default;
    ~PrinterDryingStationState() = default;

    PrinterDryingStationState(const PrinterDryingStationState&) = delete;
    PrinterDryingStationState& operator=(const PrinterDryingStationState&) = delete;

    void init_subjects(bool register_xml = true);
    void deinit_subjects();

    /// Fold one station status object (snapshot or delta) in and republish.
    void apply_status(const nlohmann::json& object);

    /// Forget the station: nothing present, every reading back to its default.
    /// For a printer switch and for Klipper leaving ready, after which the next
    /// subscription snapshot carries the full object again.
    void reset();

    /// The station's whole reading as last folded.
    const drying_station::Status& status() const {
        return status_;
    }

    /// True while a station is plugged in and answering, or is mid firmware
    /// update (when it stops answering for a while).
    bool present() const {
        return lv_subject_get_int(const_cast<lv_subject_t*>(&present_)) != 0;
    }

    lv_subject_t* get_present_subject() {
        return &present_;
    }

    /// Re-notify chamber @p index's keep-dry subject, so a switch the user
    /// flipped returns to what the station reports when the command fails.
    void renotify_keep_dry(int index);
    /// Re-notify the station's sound subject, so the Sound switch returns to
    /// what the station reports when the command fails.
    void renotify_sound();

  private:
    struct ChamberSubjects {
        lv_subject_t state{};
        lv_subject_t running{};
        lv_subject_t has_job{};
        lv_subject_t keep_dry{};
        lv_subject_t fault{};
        lv_subject_t name{};
        lv_subject_t state_text{};
        lv_subject_t humidity_text{};
        lv_subject_t temp_text{};
        lv_subject_t remaining_text{};
        lv_subject_t job_text{};
        lv_subject_t fault_text{};
        char name_buf[32] = {};
        char state_text_buf[48] = {};
        char humidity_text_buf[16] = {};
        char temp_text_buf[16] = {};
        char remaining_text_buf[32] = {};
        char job_text_buf[96] = {};
        char fault_text_buf[160] = {};
    };

    void publish();
    void publish_chamber(int index);

    SubjectManager subjects_;
    bool subjects_initialized_ = false;
    drying_station::Status status_;

    lv_subject_t present_{};
    lv_subject_t update_available_{};
    lv_subject_t updating_{};
    lv_subject_t update_progress_{};
    lv_subject_t any_running_{};
    lv_subject_t both_idle_{};
    lv_subject_t alert_{};
    lv_subject_t sound_known_{};
    lv_subject_t sound_{};
    lv_subject_t firmware_text_{};
    lv_subject_t update_text_{};
    lv_subject_t alert_text_{};
    char firmware_text_buf_[96] = {};
    char update_text_buf_[128] = {};
    char alert_text_buf_[128] = {};

    std::array<ChamberSubjects, kChamberCount> chambers_{};
};

} // namespace helix
