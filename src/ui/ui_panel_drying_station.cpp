// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui_panel_drying_station.h"

#include "ui_callback_helpers.h"
#include "ui_error_reporting.h"
#include "ui_modal.h"
#include "ui_subject_registry.h"

#include "core/static_panel_registry.h"
#include "core/static_subject_registry.h"
#include "exception_policy.h"
#include "format_utils.h"
#include "i_moonraker_api.h"
#include "printer_state.h"
#include "translation_loader.h"

#include <spdlog/fmt/fmt.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cstdlib>
#include <memory>

namespace helix {

namespace ds = drying_station;

namespace {

std::unique_ptr<DryingStationPanel> g_drying_station_panel;

/// Chamber index carried in an event's user_data ("0" or "1"), or -1.
int chamber_from_event(lv_event_t* e) {
    const auto* ud = static_cast<const char*>(lv_event_get_user_data(e));
    if (!ud) {
        return -1;
    }
    const int index = std::atoi(ud);
    return (index == 0 || index == 1) ? index : -1;
}

/// Signed step carried in an event's user_data ("-5", "30").
int step_from_event(lv_event_t* e) {
    const auto* ud = static_cast<const char*>(lv_event_get_user_data(e));
    return ud ? std::atoi(ud) : 0;
}

/// A translated format filled in; the unformatted translation stands in if a
/// mistranslated placeholder makes formatting fail.
template <typename... Args> std::string tr_format(const char* tag, const Args&... args) {
    std::string out = lv_tr(tag);
    contain_exceptions("[DryingStationPanel] format",
                       [&] { out = fmt::format(fmt::runtime(lv_tr(tag)), args...); });
    return out;
}

std::string degrees(int c) {
    return fmt::format("{}°C", c);
}

/// The Start dialog. Everything it shows is the panel's draft.
class DryingStationStartModal : public Modal {
  public:
    const char* get_name() const override {
        return "Drying Station Start";
    }
    const char* component_name() const override {
        return "drying_station_start_modal";
    }

  protected:
    void on_show() override {
        wire_ok_button("btn_primary");
        wire_cancel_button("btn_secondary");
        if (lv_obj_t* dropdown = find_widget("preset_dropdown")) {
            auto& panel = get_global_drying_station_panel();
            lv_dropdown_set_options(dropdown, panel.preset_options().c_str());
            lv_dropdown_set_selected(dropdown, static_cast<uint32_t>(panel.draft().preset_index));
        }
    }

    void on_ok() override {
        get_global_drying_station_panel().start(get_global_drying_station_panel().draft());
        hide();
    }
};

} // namespace

DryingStationPanel& get_global_drying_station_panel() {
    if (!g_drying_station_panel) {
        spdlog::error("[Drying Station Panel] used before initialization");
        helix::throw_or_abort(std::runtime_error("DryingStationPanel not initialized"));
    }
    return *g_drying_station_panel;
}

void init_global_drying_station_panel(PrinterState& printer_state, IMoonrakerAPI* api) {
    g_drying_station_panel = std::make_unique<DryingStationPanel>(printer_state, api);
    StaticPanelRegistry::instance().register_destroy("DryingStationPanel",
                                                     []() { g_drying_station_panel.reset(); });
}

DryingStationPanel::DryingStationPanel(PrinterState& printer_state, IMoonrakerAPI* api)
    : PanelBase(printer_state, api) {}

DryingStationPanel::~DryingStationPanel() {
    deinit_subjects();
}

void DryingStationPanel::init_subjects() {
    if (subjects_initialized_) {
        return;
    }
    register_xml_callbacks({
        {"on_drying_station_start",
         [](lv_event_t* e) {
             const int chamber = chamber_from_event(e);
             if (chamber >= 0) {
                 get_global_drying_station_panel().open_start_dialog(target_for(chamber));
             }
         }},
        {"on_drying_station_start_both",
         [](lv_event_t*) { get_global_drying_station_panel().open_start_dialog(Target::Both); }},
        {"on_drying_station_pause_resume",
         [](lv_event_t* e) {
             const int chamber = chamber_from_event(e);
             if (chamber >= 0) {
                 get_global_drying_station_panel().toggle_pause(chamber);
             }
         }},
        {"on_drying_station_stop",
         [](lv_event_t* e) {
             const int chamber = chamber_from_event(e);
             if (chamber >= 0) {
                 get_global_drying_station_panel().stop(chamber);
             }
         }},
        {"on_drying_station_keep_dry",
         [](lv_event_t* e) {
             const int chamber = chamber_from_event(e);
             auto* sw = lv_event_get_target_obj(e);
             if (chamber >= 0 && sw) {
                 get_global_drying_station_panel().set_keep_dry(
                     chamber, lv_obj_has_state(sw, LV_STATE_CHECKED));
             }
         }},
        {"on_drying_station_sound",
         [](lv_event_t* e) {
             auto* sw = lv_event_get_target_obj(e);
             if (sw) {
                 get_global_drying_station_panel().set_sound(
                     lv_obj_has_state(sw, LV_STATE_CHECKED));
             }
         }},
        {"on_drying_station_update",
         [](lv_event_t*) { get_global_drying_station_panel().request_firmware_update(); }},
        {"on_drying_station_preset_changed",
         [](lv_event_t* e) {
             auto* dropdown = lv_event_get_target_obj(e);
             if (dropdown) {
                 get_global_drying_station_panel().select_preset(
                     static_cast<size_t>(lv_dropdown_get_selected(dropdown)));
             }
         }},
        {"on_drying_station_temp_step",
         [](lv_event_t* e) { get_global_drying_station_panel().step_temp(step_from_event(e)); }},
        {"on_drying_station_time_step",
         [](lv_event_t* e) { get_global_drying_station_panel().step_minutes(step_from_event(e)); }},
    });

    UI_MANAGED_SUBJECT_STRING(start_title_, start_title_buf_, "", "drying_station_start_title",
                              subjects_);
    UI_MANAGED_SUBJECT_STRING(start_temp_text_, start_temp_text_buf_, "",
                              "drying_station_start_temp_text", subjects_);
    UI_MANAGED_SUBJECT_STRING(start_time_text_, start_time_text_buf_, "",
                              "drying_station_start_time_text", subjects_);
    UI_MANAGED_SUBJECT_STRING(start_range_text_, start_range_text_buf_, "",
                              "drying_station_start_range_text", subjects_);

    // Runs from StaticSubjectRegistry::deinit_all(), after StaticPanelRegistry
    // may already have destroyed the panel.
    StaticSubjectRegistry::instance().register_deinit("DryingStationPanel", []() {
        if (g_drying_station_panel) {
            g_drying_station_panel->deinit_subjects();
        }
    });
    subjects_initialized_ = true;
}

void DryingStationPanel::deinit_subjects() {
    deinit_subjects_base(subjects_);
}

void DryingStationPanel::setup(lv_obj_t* panel, lv_obj_t* parent_screen) {
    PanelBase::setup(panel, parent_screen);
    if (!panel_) {
        spdlog::error("[{}] NULL panel", get_name());
        return;
    }
    spdlog::debug("[{}] Setup complete", get_name());
}

DryingStationPanel::Target DryingStationPanel::target_for(int chamber) {
    return chamber == 0 ? Target::A : Target::B;
}

void DryingStationPanel::send(const std::string& gcode, const char* error_tag) {
    if (gcode.empty()) {
        return;
    }
    if (!api_) {
        spdlog::warn("[{}] No printer connection for '{}'", get_name(), gcode);
        return;
    }
    spdlog::info("[{}] Sending: {}", get_name(), gcode);
    api_->execute_gcode(
        gcode, [gcode]() { spdlog::debug("[Drying Station Panel] '{}' accepted", gcode); },
        [gcode, error_tag](const MoonrakerError& err) {
            spdlog::error("[Drying Station Panel] '{}' failed: {}", gcode, err.message);
            ui::notify_error_tr(error_tag, err);
        });
}

void DryingStationPanel::toggle_pause(int chamber) {
    const auto& status = printer_state_.drying_station_state().status();
    if (chamber < 0 || chamber >= static_cast<int>(status.chambers.size())) {
        return;
    }
    const auto state = status.chambers[static_cast<size_t>(chamber)].state;
    if (state == ds::RunState::Paused) {
        send(ds::resume_gcode(target_for(chamber)), TR_NOOP("Could not resume drying: {}"));
    } else if (state == ds::RunState::Drying) {
        send(ds::pause_gcode(target_for(chamber)), TR_NOOP("Could not pause drying: {}"));
    }
}

void DryingStationPanel::stop(int chamber) {
    if (chamber < 0 || chamber > 1) {
        return;
    }
    send(ds::stop_gcode(target_for(chamber)), TR_NOOP("Could not stop drying: {}"));
}

void DryingStationPanel::set_keep_dry(int chamber, bool enable) {
    if (chamber < 0 || chamber > 1) {
        return;
    }
    const std::string gcode = ds::keep_dry_gcode(target_for(chamber), enable);
    if (!api_) {
        printer_state_.drying_station_state().renotify_keep_dry(chamber);
        return;
    }
    spdlog::info("[{}] Sending: {}", get_name(), gcode);
    auto tok = lifetime_.token();
    api_->execute_gcode(
        gcode, [gcode]() { spdlog::debug("[Drying Station Panel] '{}' accepted", gcode); },
        [this, tok, chamber, gcode](const MoonrakerError& err) {
            spdlog::error("[Drying Station Panel] '{}' failed: {}", gcode, err.message);
            ui::notify_error_tr(TR_NOOP("Could not change keep dry: {}"), err);
            tok.defer("DryingStation::keep_dry_refused", [this, chamber]() {
                printer_state_.drying_station_state().renotify_keep_dry(chamber);
            });
        });
}

void DryingStationPanel::set_sound(bool enable) {
    const std::string gcode = ds::sound_gcode(enable);
    if (!api_) {
        printer_state_.drying_station_state().renotify_sound();
        return;
    }
    spdlog::info("[{}] Sending: {}", get_name(), gcode);
    auto tok = lifetime_.token();
    api_->execute_gcode(
        gcode, [gcode]() { spdlog::debug("[Drying Station Panel] '{}' accepted", gcode); },
        [this, tok, gcode](const MoonrakerError& err) {
            spdlog::error("[Drying Station Panel] '{}' failed: {}", gcode, err.message);
            ui::notify_error_tr(TR_NOOP("Could not change the dryer sound: {}"), err);
            tok.defer("DryingStation::sound_refused",
                      [this]() { printer_state_.drying_station_state().renotify_sound(); });
        });
}

void DryingStationPanel::start(const StartDraft& draft) {
    if (draft.preset_index >= presets_.size()) {
        spdlog::warn("[{}] Start with no preset selected", get_name());
        return;
    }
    const auto& preset = presets_[draft.preset_index];
    const std::string gcode =
        ds::start_gcode(draft.target, preset.name, ds::clamp_temp(preset, draft.temp_c),
                        ds::clamp_minutes(draft.minutes));
    if (gcode.empty()) {
        spdlog::warn("[{}] Preset name '{}' cannot be sent as a G-code parameter", get_name(),
                     preset.name);
        ui::notify_error_tr(TR_NOOP("The dryer preset {} cannot be started from here."),
                            preset.name);
        return;
    }
    send(gcode, TR_NOOP("Could not start drying: {}"));
}

void DryingStationPanel::install_firmware_update() {
    send(ds::firmware_update_gcode(), TR_NOOP("Could not update the dryer firmware: {}"));
}

void DryingStationPanel::request_firmware_update() {
    const auto& status = printer_state_.drying_station_state().status();
    const std::string message =
        status.firmware_version.empty()
            ? std::string(lv_tr("Install the dryer firmware the printer holds? The dryer "
                                "restarts and takes about 30 seconds."))
            : tr_format(
                  TR_NOOP("Update the dryer from {} to {}? The dryer restarts and takes about "
                          "30 seconds."),
                  status.version, status.firmware_version);
    ui::ConfirmOptions opts;
    opts.owner_token = lifetime_.token();
    ui::modal_confirm(
        lv_tr("Update Dryer Firmware?"), message.c_str(), ::ModalSeverity::Warning, lv_tr("Update"),
        [this]() { install_firmware_update(); }, opts);
}

std::string DryingStationPanel::preset_options() const {
    std::string options;
    for (const auto& p : presets_) {
        if (!options.empty()) {
            options += '\n';
        }
        options += fmt::format("{} {}, {}", p.name, degrees(p.temp_c),
                               format::duration(ds::clamp_minutes(p.minutes) * 60));
    }
    return options;
}

void DryingStationPanel::open_start_dialog(Target target) {
    presets_ = printer_state_.drying_station_state().status().presets;
    if (presets_.empty()) {
        ui::notify_tr(ToastSeverity::WARNING,
                      TR_NOOP("The dryer has not reported its presets yet."));
        return;
    }
    reset_draft(target, 0);
    auto modal = std::make_unique<DryingStationStartModal>();
    if (!modal->show(lv_screen_active())) {
        return;
    }
    lv_obj_t* backdrop = modal->backdrop();
    ModalStack::instance().assume_ownership(backdrop, std::move(modal));
}

void DryingStationPanel::reset_draft(Target target, size_t index) {
    if (presets_.empty()) {
        presets_ = printer_state_.drying_station_state().status().presets;
    }
    draft_.target = target;
    draft_.preset_index = 0;
    select_preset(index);
}

void DryingStationPanel::select_preset(size_t index) {
    if (index >= presets_.size()) {
        return;
    }
    const auto& preset = presets_[index];
    draft_.preset_index = index;
    draft_.temp_c = ds::clamp_temp(preset, preset.temp_c);
    draft_.minutes = ds::clamp_minutes(preset.minutes);
    publish_draft();
}

void DryingStationPanel::step_temp(int delta_c) {
    if (draft_.preset_index >= presets_.size()) {
        return;
    }
    draft_.temp_c = ds::clamp_temp(presets_[draft_.preset_index], draft_.temp_c + delta_c);
    publish_draft();
}

void DryingStationPanel::step_minutes(int delta_min) {
    draft_.minutes = ds::clamp_minutes(draft_.minutes + delta_min);
    publish_draft();
}

void DryingStationPanel::publish_draft() {
    if (!subjects_initialized_) {
        return;
    }
    std::string title;
    switch (draft_.target) {
    case Target::A:
        title = tr_format(TR_NOOP("Dry Chamber {}"), "A");
        break;
    case Target::B:
        title = tr_format(TR_NOOP("Dry Chamber {}"), "B");
        break;
    case Target::Both:
        title = lv_tr("Dry Both Chambers");
        break;
    }
    ui::copy_string_if_changed(&start_title_, title.c_str());
    ui::copy_string_if_changed(&start_temp_text_, degrees(draft_.temp_c).c_str());
    ui::copy_string_if_changed(&start_time_text_, format::duration(draft_.minutes * 60).c_str());
    std::string range;
    if (draft_.preset_index < presets_.size()) {
        const auto& preset = presets_[draft_.preset_index];
        range =
            fmt::format("{} - {}", degrees(ds::kMinTempC), degrees(ds::clamp_temp(preset, 1000)));
    }
    ui::copy_string_if_changed(&start_range_text_, range.c_str());
}

} // namespace helix
