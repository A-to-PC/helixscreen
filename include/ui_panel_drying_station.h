// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ui_panel_base.h"

#include "async_lifetime_guard.h"
#include "drying_station.h"

#include <string>
#include <vector>

namespace helix {

/**
 * @brief The attached filament drying station: both chambers and the station's
 *        firmware.
 *
 * A navigation-bar tab that exists only while a station is attached
 * (drying_station_present). The chamber cards bind the subjects
 * PrinterDryingStationState publishes; this class holds the commands the
 * buttons send and the draft of the Start dialog.
 *
 * Every command goes out through IMoonrakerAPI::execute_gcode, and a refusal
 * comes back as a Klipper error shown the way other command errors are.
 */
class DryingStationPanel : public PanelBase {
  public:
    using Target = helix::drying_station::Target;

    /// What the Start dialog will send.
    struct StartDraft {
        Target target = Target::A;
        size_t preset_index = 0;
        int temp_c = 0;
        int minutes = 0;
    };

    DryingStationPanel(helix::PrinterState& printer_state, helix::IMoonrakerAPI* api);
    ~DryingStationPanel() override;

    void init_subjects() override;
    void deinit_subjects();
    void setup(lv_obj_t* panel, lv_obj_t* parent_screen) override;

    const char* get_name() const override {
        return "Drying Station Panel";
    }
    const char* get_xml_component_name() const override {
        return "drying_station_panel";
    }

    // --- Commands, one per control. Public so tests can drive them. ---

    /// Pause a running chamber, or resume a paused one.
    void toggle_pause(int chamber);
    void stop(int chamber);
    /// Turn the chamber's keep-dry hold on or off. The switch shows what the
    /// station reports, so a refused command puts it back.
    void set_keep_dry(int chamber, bool enable);
    /// Turn the station's finish tune on or off. One setting for the whole
    /// station; the switch shows what the station reports, so a refused
    /// command puts it back.
    void set_sound(bool enable);
    /// Send the draft as a drying start.
    void start(const StartDraft& draft);
    /// Install the printer's station firmware, without asking. The confirm
    /// dialog in front of it is request_firmware_update().
    void install_firmware_update();
    /// Ask first, then install_firmware_update().
    void request_firmware_update();

    // --- The Start dialog's draft ---

    /// Open the Start dialog for @p target, seeded from the first preset.
    void open_start_dialog(Target target);
    /// Seed the draft for @p target from preset @p index (its own temperature
    /// and length) and republish the dialog's texts.
    void reset_draft(Target target, size_t index);
    void select_preset(size_t index);
    void step_temp(int delta_c);
    void step_minutes(int delta_min);
    const StartDraft& draft() const {
        return draft_;
    }
    /// The dialog's dropdown options: one "name temp°C, length" line per preset.
    std::string preset_options() const;

  private:
    /// Target for a chamber index (0 = A, 1 = B).
    static Target target_for(int chamber);
    void send(const std::string& gcode, const char* error_tag);
    void publish_draft();

    SubjectManager subjects_;
    lv_subject_t start_title_{};
    lv_subject_t start_temp_text_{};
    lv_subject_t start_time_text_{};
    lv_subject_t start_range_text_{};
    char start_title_buf_[64] = {};
    char start_temp_text_buf_[16] = {};
    char start_time_text_buf_[32] = {};
    char start_range_text_buf_[64] = {};

    StartDraft draft_;
    /// Presets as they were when the dialog opened; the draft indexes these.
    std::vector<helix::drying_station::Preset> presets_;
    helix::AsyncLifetimeGuard lifetime_;
};

DryingStationPanel& get_global_drying_station_panel();
void init_global_drying_station_panel(helix::PrinterState& printer_state,
                                      helix::IMoonrakerAPI* api);

} // namespace helix
