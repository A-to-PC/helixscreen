// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The attached filament drying station: the provider module's parse and
// commands, PrinterState publishing the station's subjects, and the drying
// station panel's controls sending the right commands.

#include "ui_panel_drying_station.h"

#include "../lvgl_ui_test_fixture.h"
#include "../test_helpers/gcode_recording_api.h"
#include "core/update_queue.h"
#include "drying_station.h"
#include "klippy_state.h"
#include "moonraker_client_mock.h"
#include "printer_discovery.h"
#include "printer_state.h"

#include <algorithm>
#include <cstdlib>
#include <string>

#include "../catch_amalgamated.hpp"
#include "hv/json.hpp"

using helix::get_global_drying_station_panel;
using helix::init_global_drying_station_panel;
using helix::PrinterDiscovery;
using nlohmann::json;
namespace ds = helix::drying_station;

namespace {

PrinterDiscovery hardware_with_objects(const std::vector<std::string>& names) {
    PrinterDiscovery hw;
    json objects = json::array();
    for (const auto& n : names) {
        objects.push_back(n);
    }
    hw.parse_objects(objects);
    return hw;
}

json idle_chamber(int humidity, int temperature) {
    return {{"state", "idle"},          {"run_type", "none"},
            {"humidity", humidity},     {"temperature", temperature},
            {"remaining", 0},           {"keep_dry", false},
            {"lifetime_minutes", 1200}, {"faults", json::array()},
            {"material", ""},           {"target", 0}};
}

/// The whole object as a real station reports it, idle.
json idle_station() {
    return {{"connected", true},
            {"in_bootloader", false},
            {"version", "V1.0.5"},
            {"version_full", "VDS V1.0.5 (2025-06-01)"},
            {"firmware_version", "V1.0.5"},
            {"update_available", false},
            {"updating", false},
            {"update_progress", 0},
            {"update_message", ""},
            {"screen_fault", false},
            {"last_error", ""},
            {"chamber_a", idle_chamber(32, 28)},
            {"chamber_b", idle_chamber(40, 27)},
            {"settings", json::array({1, 2, 3, 4, 5, 6, 7, 8, 9, 10})},
            {"presets",
             json::array({{{"name", "PLA"}, {"temp", 50}, {"minutes", 240}, {"max", 55}},
                          {{"name", "PETG"}, {"temp", 65}, {"minutes", 360}, {"max", 70}}})}};
}

} // namespace

// ============================================================================
// Provider module
// ============================================================================

TEST_CASE("drying station: subscribed only where the firmware publishes it", "[drying_station]") {
    const PrinterDiscovery with = hardware_with_objects({"extruder", "ff_vds", "ff_toolchange"});
    CHECK(ds::firmware_reports_drying_station(with));
    CHECK(ds::required_status_objects(with) == json{{"ff_vds", nullptr}});

    const PrinterDiscovery without = hardware_with_objects({"extruder", "ff_toolchange"});
    CHECK_FALSE(ds::firmware_reports_drying_station(without));
    CHECK(ds::required_status_objects(without).empty());
    CHECK(ds::find_status(without, json{{"ff_vds", idle_station()}}) == nullptr);
}

TEST_CASE("drying station: a full idle report parses field by field", "[drying_station]") {
    ds::Status s;
    REQUIRE(ds::apply_status(s, idle_station()));
    CHECK(s.connected);
    CHECK_FALSE(s.in_bootloader);
    CHECK(s.version == "V1.0.5");
    CHECK(s.firmware_version == "V1.0.5");
    CHECK_FALSE(s.update_available);
    CHECK(s.chambers[0].state == ds::RunState::Idle);
    CHECK(s.chambers[0].run_type == "none");
    CHECK(s.chambers[0].humidity_pct == 32);
    CHECK(s.chambers[0].temperature_c == 28);
    CHECK(s.chambers[0].remaining_min == 0);
    CHECK_FALSE(s.chambers[0].keep_dry);
    CHECK(s.chambers[0].faults.empty());
    CHECK(s.chambers[0].material.empty());
    CHECK(s.chambers[0].target_c == 0);
    CHECK(s.chambers[1].humidity_pct == 40);
    REQUIRE(s.presets.size() == 2);
    CHECK(s.presets[1].name == "PETG");
    CHECK(s.presets[1].temp_c == 65);
    CHECK(s.presets[1].minutes == 360);
    CHECK(s.presets[1].max_temp_c == 70);
}

TEST_CASE("drying station: a delta changes only what it carries", "[drying_station]") {
    ds::Status s;
    REQUIRE(ds::apply_status(s, idle_station()));

    // Klipper sends a changed field whole, and nothing else.
    json running = idle_chamber(30, 45);
    running["state"] = "drying";
    running["run_type"] = "drying";
    running["remaining"] = 200;
    running["material"] = "PLA";
    running["target"] = 50;
    running["faults"] = json::array({"fan", "heater"});
    REQUIRE(ds::apply_status(s, json{{"chamber_b", running}}));
    CHECK(s.chambers[1].state == ds::RunState::Drying);
    CHECK(s.chambers[1].material == "PLA");
    CHECK(s.chambers[1].target_c == 50);
    CHECK(s.chambers[1].faults == std::vector<std::string>{"fan", "heater"});
    // Untouched: the other chamber, the firmware line, the presets.
    CHECK(s.chambers[0].state == ds::RunState::Idle);
    CHECK(s.version == "V1.0.5");
    CHECK(s.presets.size() == 2);

    REQUIRE(ds::apply_status(s, json{{"updating", true}, {"update_progress", 140}}));
    CHECK(s.updating);
    CHECK(s.update_progress == 100); // clamped
    CHECK(s.connected);              // not in the frame, so unchanged

    CHECK_FALSE(ds::apply_status(s, json::array()));
}

TEST_CASE("drying station: run temperatures and lengths are clamped", "[drying_station]") {
    const ds::Preset pla{"PLA", 50, 240, 55};
    CHECK(ds::clamp_temp(pla, 40) == ds::kMinTempC);
    CHECK(ds::clamp_temp(pla, 52) == 52);
    CHECK(ds::clamp_temp(pla, 90) == 55);
    // A preset that reports no ceiling is capped at its own temperature.
    CHECK(ds::clamp_temp(ds::Preset{"X", 60, 240, 0}, 80) == 60);
    CHECK(ds::clamp_minutes(10) == 60);
    CHECK(ds::clamp_minutes(300) == 300);
    CHECK(ds::clamp_minutes(5000) == 2880);
}

TEST_CASE("drying station: the G-code each control sends", "[drying_station]") {
    using T = ds::Target;
    CHECK(ds::start_gcode(T::A, "PLA", 55, 240) ==
          "VDS_DRY CHAMBER=A MATERIAL=PLA TEMP=55 MINUTES=240");
    CHECK(ds::start_gcode(T::Both, "PETG", 65, 360) ==
          "VDS_DRY CHAMBER=AB MATERIAL=PETG TEMP=65 MINUTES=360");
    // A name with a space stays one parameter.
    CHECK(ds::start_gcode(T::B, "Silk PLA", 50, 120) ==
          "VDS_DRY CHAMBER=B MATERIAL=\"Silk PLA\" TEMP=50 MINUTES=120");
    // A name that could inject a second command is not sent at all.
    CHECK(ds::start_gcode(T::A, "PLA\nM112", 50, 120).empty());
    CHECK(ds::start_gcode(T::A, "", 50, 120).empty());

    CHECK(ds::pause_gcode(T::A) == "VDS_PAUSE CHAMBER=A");
    CHECK(ds::resume_gcode(T::B) == "VDS_RESUME CHAMBER=B");
    CHECK(ds::stop_gcode(T::Both) == "VDS_STOP CHAMBER=AB");
    CHECK(ds::keep_dry_gcode(T::A, true) == "VDS_KEEP_DRY CHAMBER=A ENABLE=1");
    CHECK(ds::keep_dry_gcode(T::B, false) == "VDS_KEEP_DRY CHAMBER=B ENABLE=0");
    CHECK(ds::firmware_update_gcode() == "VDS_FIRMWARE_UPDATE");
    CHECK(ds::sound_gcode(true) == "VDS_SOUND ENABLE=1");
    CHECK(ds::sound_gcode(false) == "VDS_SOUND ENABLE=0");
}

// ============================================================================
// PrinterState subjects and the panel
// ============================================================================

namespace {

class DryingStationFixture : public LVGLUITestFixture {
  public:
    DryingStationFixture() {
        state().set_hardware(hardware_with_objects({"extruder", "heater_bed", "ff_vds"}));
        init_global_drying_station_panel(state(), &api_);
        get_global_drying_station_panel().init_subjects();
    }

    ~DryingStationFixture() override {
        if (panel_) {
            lv_obj_delete(panel_);
        }
        helix::ui::UpdateQueue::instance().drain();
        // The global panel must not outlive the API it points at.
        init_global_drying_station_panel(state(), nullptr);
        state().drying_station_state().reset();
    }

    static lv_subject_t* subject(const char* name) {
        lv_subject_t* s = lv_xml_get_subject(nullptr, name);
        REQUIRE(s != nullptr);
        return s;
    }
    static int int_of(const char* name) {
        return lv_subject_get_int(subject(name));
    }
    static std::string text_of(const char* name) {
        return lv_subject_get_string(subject(name));
    }

    void report(const json& station) {
        state().update_from_status(json{{"ff_vds", station}});
    }

    lv_obj_t* create_panel() {
        panel_ =
            static_cast<lv_obj_t*>(lv_xml_create(test_screen(), "drying_station_panel", nullptr));
        REQUIRE(panel_ != nullptr);
        return panel_;
    }

    lv_obj_t* widget(const char* name) {
        lv_obj_t* w = lv_obj_find_by_name(panel_, name);
        INFO("widget " << name);
        REQUIRE(w != nullptr);
        return w;
    }

    static bool hidden(lv_obj_t* obj) {
        return lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }

    MoonrakerClientMock client_{MoonrakerClientMock::PrinterType::VORON_24};
    helix::test::GcodeRecordingApi api_{client_, state()};
    lv_obj_t* panel_ = nullptr;
};

} // namespace

TEST_CASE_METHOD(DryingStationFixture, "drying station: present follows connected",
                 "[drying_station][printer_state]") {
    CHECK(int_of("drying_station_present") == 0);

    report(idle_station());
    CHECK(int_of("drying_station_present") == 1);
    CHECK(state().drying_station_state().present());

    report(json{{"connected", false}});
    CHECK(int_of("drying_station_present") == 0);

    // Mid firmware update the station stops answering, and its tab stays.
    report(json{{"updating", true}, {"update_progress", 40}, {"update_message", "Flashing"}});
    CHECK(int_of("drying_station_present") == 1);
    CHECK(int_of("drying_station_updating") == 1);
    CHECK(int_of("drying_station_update_progress") == 40);
    CHECK(text_of("drying_station_update_text") == "Flashing (40%)");

    report(json{{"updating", false}});
    CHECK(int_of("drying_station_present") == 0);

    // A frame without the object changes nothing.
    report(json{{"connected", true}});
    state().update_from_status(json{{"extruder", {{"temperature", 200.0}}}});
    CHECK(int_of("drying_station_present") == 1);
}

TEST_CASE_METHOD(DryingStationFixture, "drying station: a printer without the object stays absent",
                 "[drying_station][printer_state]") {
    state().set_hardware(hardware_with_objects({"extruder", "heater_bed"}));
    report(idle_station());
    CHECK(int_of("drying_station_present") == 0);
}

TEST_CASE_METHOD(DryingStationFixture, "drying station: chamber readings reach their subjects",
                 "[drying_station][printer_state]") {
    report(idle_station());
    CHECK(text_of("drying_station_chamber_0_name") == "Chamber A");
    CHECK(text_of("drying_station_chamber_1_name") == "Chamber B");
    CHECK(text_of("drying_station_chamber_0_state_text") == "Idle");
    CHECK(text_of("drying_station_chamber_0_humidity_text") == "32%");
    CHECK(text_of("drying_station_chamber_0_temp_text") == "28\xc2\xb0"
                                                           "C");
    CHECK(text_of("drying_station_chamber_0_remaining_text") == "--");
    CHECK(int_of("drying_station_chamber_0_running") == 0);
    CHECK(int_of("drying_station_chamber_0_has_job") == 0);
    CHECK(int_of("drying_station_both_idle") == 1);
    CHECK(text_of("drying_station_firmware_text") == "Firmware V1.0.5");
    CHECK(int_of("drying_station_update_available") == 0);

    json drying = idle_chamber(18, 49);
    drying["state"] = "drying";
    drying["run_type"] = "drying";
    drying["remaining"] = 195;
    drying["material"] = "PLA";
    drying["target"] = 50;
    drying["keep_dry"] = true;
    json faulted = idle_chamber(40, 27);
    faulted["faults"] = json::array({"heater", "humidity_sensor"});
    report(json{{"chamber_a", drying}, {"chamber_b", faulted}});

    CHECK(int_of("drying_station_chamber_0_state") == 1);
    CHECK(text_of("drying_station_chamber_0_state_text") == "Drying");
    CHECK(int_of("drying_station_chamber_0_running") == 1);
    CHECK(text_of("drying_station_chamber_0_remaining_text") == "3h 15m");
    CHECK(int_of("drying_station_chamber_0_has_job") == 1);
    CHECK(text_of("drying_station_chamber_0_job_text") == "PLA at 50\xc2\xb0"
                                                          "C");
    CHECK(int_of("drying_station_chamber_0_keep_dry") == 1);
    CHECK(int_of("drying_station_any_running") == 1);
    CHECK(int_of("drying_station_both_idle") == 0);
    CHECK(int_of("drying_station_chamber_1_fault") == 1);
    CHECK(text_of("drying_station_chamber_1_fault_text") == "Fault: Heater, Humidity sensor");

    report(json{{"update_available", true}, {"firmware_version", "V1.0.6"}});
    CHECK(int_of("drying_station_update_available") == 1);
    CHECK(text_of("drying_station_firmware_text") == "Firmware V1.0.5 \xc2\xb7 V1.0.6 available");
}

TEST_CASE_METHOD(DryingStationFixture, "drying station: Klipper leaving ready forgets the station",
                 "[drying_station][printer_state]") {
    state().update_from_status(json{{"webhooks", {{"state", "ready"}}}});
    REQUIRE(lv_subject_get_int(state().network_state().get_klippy_state_subject()) ==
            static_cast<int>(helix::KlippyState::READY));
    report(idle_station());
    REQUIRE(int_of("drying_station_present") == 1);
    state().update_from_status(json{{"webhooks", {{"state", "shutdown"}}}});
    helix::ui::UpdateQueue::instance().drain();
    CHECK(int_of("drying_station_present") == 0);
}

TEST_CASE_METHOD(DryingStationFixture, "drying station panel: each control sends its command",
                 "[drying_station][panel]") {
    json a = idle_chamber(18, 49);
    a["state"] = "drying";
    a["run_type"] = "drying";
    a["remaining"] = 100;
    json b = idle_chamber(30, 30);
    b["state"] = "paused";
    b["run_type"] = "drying";
    b["remaining"] = 100;
    json station = idle_station();
    station["chamber_a"] = a;
    station["chamber_b"] = b;
    report(station);
    create_panel();

    SECTION("Pause on a drying chamber, Resume on a paused one") {
        lv_obj_t* pause_a = widget("pause_button_0");
        lv_obj_t* resume_b = widget("resume_button_1");
        CHECK_FALSE(hidden(pause_a));
        CHECK(hidden(widget("resume_button_0")));
        CHECK_FALSE(hidden(resume_b));
        CHECK(hidden(widget("start_button_0")));
        lv_obj_send_event(pause_a, LV_EVENT_CLICKED, nullptr);
        lv_obj_send_event(resume_b, LV_EVENT_CLICKED, nullptr);
        REQUIRE(api_.sent ==
                std::vector<std::string>{"VDS_PAUSE CHAMBER=A", "VDS_RESUME CHAMBER=B"});
    }

    SECTION("Stop") {
        lv_obj_send_event(widget("stop_button_1"), LV_EVENT_CLICKED, nullptr);
        REQUIRE(api_.sent == std::vector<std::string>{"VDS_STOP CHAMBER=B"});
    }

    SECTION("Keep dry sends what the switch now shows") {
        lv_obj_t* sw = widget("keep_dry_switch_1");
        lv_obj_add_state(sw, LV_STATE_CHECKED);
        lv_obj_send_event(sw, LV_EVENT_VALUE_CHANGED, nullptr);
        REQUIRE(api_.sent == std::vector<std::string>{"VDS_KEEP_DRY CHAMBER=B ENABLE=1"});
    }

    SECTION("A refused keep dry puts the switch back") {
        api_.fail.insert("VDS_KEEP_DRY CHAMBER=A ENABLE=1");
        lv_obj_t* sw = widget("keep_dry_switch_0");
        lv_obj_add_state(sw, LV_STATE_CHECKED);
        lv_obj_send_event(sw, LV_EVENT_VALUE_CHANGED, nullptr);
        helix::ui::UpdateQueue::instance().drain();
        CHECK_FALSE(lv_obj_has_state(sw, LV_STATE_CHECKED));
    }
}

TEST_CASE_METHOD(DryingStationFixture, "drying station panel: Start sends the adjusted preset",
                 "[drying_station][panel]") {
    report(idle_station());
    auto& panel = get_global_drying_station_panel();

    SECTION("one chamber, preset defaults") {
        panel.reset_draft(ds::Target::A, 0);
        panel.start(panel.draft());
        REQUIRE(api_.sent ==
                std::vector<std::string>{"VDS_DRY CHAMBER=A MATERIAL=PLA TEMP=50 MINUTES=240"});
    }

    SECTION("both chambers, temperature capped at the preset's maximum, time stepped") {
        panel.reset_draft(ds::Target::Both, 1);
        panel.step_temp(5);
        panel.step_temp(5); // 75 asked, PETG allows 70
        panel.step_minutes(30);
        CHECK(lv_subject_get_string(subject("drying_station_start_temp_text")) ==
              std::string("70\xc2\xb0"
                          "C"));
        CHECK(lv_subject_get_string(subject("drying_station_start_time_text")) ==
              std::string("6h 30m"));
        panel.start(panel.draft());
        REQUIRE(api_.sent ==
                std::vector<std::string>{"VDS_DRY CHAMBER=AB MATERIAL=PETG TEMP=70 MINUTES=390"});
    }

    SECTION("time never leaves the station's range") {
        panel.reset_draft(ds::Target::B, 0);
        for (int i = 0; i < 20; ++i) {
            panel.step_minutes(-30);
        }
        CHECK(panel.draft().minutes == ds::kMinMinutes);
        panel.step_temp(-50);
        CHECK(panel.draft().temp_c == ds::kMinTempC);
    }

    SECTION("firmware update") {
        panel.install_firmware_update();
        REQUIRE(api_.sent == std::vector<std::string>{"VDS_FIRMWARE_UPDATE"});
    }
}

TEST_CASE_METHOD(DryingStationFixture, "drying station panel: Start and Update buttons gate",
                 "[drying_station][panel]") {
    report(idle_station());
    create_panel();
    CHECK_FALSE(hidden(widget("start_button_0")));
    CHECK_FALSE(lv_obj_has_state(widget("start_button_0"), LV_STATE_DISABLED));
    CHECK(hidden(widget("update_button")));
    CHECK(hidden(widget("chamber_fault_1")));

    report(json{{"update_available", true}, {"firmware_version", "V1.0.6"}});
    CHECK_FALSE(hidden(widget("update_button")));
    CHECK_FALSE(lv_obj_has_state(widget("update_button"), LV_STATE_DISABLED));

    json faulted = idle_chamber(40, 27);
    faulted["faults"] = json::array({"fan"});
    faulted["state"] = "drying";
    faulted["run_type"] = "drying";
    report(json{{"chamber_b", faulted}});
    CHECK_FALSE(hidden(widget("chamber_fault_1")));
    // A running chamber blocks the update and the two-chamber start.
    CHECK(lv_obj_has_state(widget("update_button"), LV_STATE_DISABLED));
    CHECK(lv_obj_has_state(widget("start_both_button"), LV_STATE_DISABLED));
}

namespace {
/// The lowest bottom edge among @p card's visible children, against the bottom
/// of the card's content box. A positive overshoot is content the card clips.
int32_t clipped_by(lv_obj_t* card) {
    lv_area_t box;
    lv_obj_get_coords(card, &box);
    const int32_t content_bottom = box.y2 - lv_obj_get_style_pad_bottom(card, LV_PART_MAIN) -
                                   lv_obj_get_style_border_width(card, LV_PART_MAIN);
    int32_t lowest = box.y1;
    for (uint32_t i = 0; i < lv_obj_get_child_count(card); ++i) {
        lv_obj_t* child = lv_obj_get_child(card, static_cast<int32_t>(i));
        if (lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN)) {
            continue;
        }
        lv_area_t c;
        lv_obj_get_coords(child, &c);
        lowest = std::max(lowest, c.y2);
    }
    return lowest - content_bottom;
}
} // namespace

// ui_card writes a local content size, so a card sized only by a bound style
// collapses on the axis the style was meant to fill; and a card squeezed to an
// equal share of a short portrait screen clips a drying chamber's buttons.
// Measuring both orientations with a drying chamber catches both.
TEST_CASE_METHOD(DryingStationFixture,
                 "drying station panel: chamber cards lay out and never clip, both orientations",
                 "[drying_station][panel]") {
    json station = idle_station();
    json a_state = idle_chamber(18, 49);
    a_state["state"] = "drying";
    a_state["run_type"] = "drying";
    a_state["remaining"] = 195;
    a_state["material"] = "PLA";
    a_state["target"] = 50;
    station["chamber_a"] = a_state;
    station["sound"] = true;
    report(station);
    lv_subject_t* portrait = lv_xml_get_subject(nullptr, "ui_is_portrait");
    REQUIRE(portrait != nullptr);
    // Restored on every exit path, so a failed REQUIRE cannot leave the shard
    // in portrait.
    struct Restore {
        lv_subject_t* subject;
        int32_t value;
        ~Restore() {
            lv_subject_set_int(subject, value);
        }
    } restore{portrait, lv_subject_get_int(portrait)};
    create_panel();
    lv_obj_t* cards = widget("chamber_cards");
    lv_obj_t* a = widget("chamber_card_0");
    lv_obj_t* b = widget("chamber_card_1");

    for (int orientation = 0; orientation < 2; ++orientation) {
        lv_subject_set_int(portrait, orientation);
        lv_obj_update_layout(panel_);
        const int32_t area_w = lv_obj_get_content_width(cards);
        INFO("portrait " << orientation << ": area w " << area_w << ", A " << lv_obj_get_width(a)
                         << "x" << lv_obj_get_height(a) << " at " << lv_obj_get_x(a) << ","
                         << lv_obj_get_y(a) << " clipped by " << clipped_by(a) << ", B "
                         << lv_obj_get_width(b) << "x" << lv_obj_get_height(b) << " at "
                         << lv_obj_get_x(b) << "," << lv_obj_get_y(b) << " clipped by "
                         << clipped_by(b));
        CHECK(clipped_by(a) <= 0);
        CHECK(clipped_by(b) <= 0);
        if (orientation == 0) {
            // Side by side, each about half the width.
            CHECK(lv_obj_get_width(a) > area_w / 3);
            CHECK(std::abs(lv_obj_get_width(a) - lv_obj_get_width(b)) <= 1);
            CHECK(lv_obj_get_x(b) >= lv_obj_get_x(a) + lv_obj_get_width(a));
            // Both fill the height, so their buttons line up at the bottom.
            CHECK(lv_obj_get_height(a) >= lv_obj_get_content_height(cards));
            CHECK(lv_obj_get_height(a) == lv_obj_get_height(b));
        } else {
            // Stacked, each the full width.
            CHECK(lv_obj_get_width(a) == area_w);
            CHECK(lv_obj_get_width(b) == area_w);
            CHECK(lv_obj_get_y(b) >= lv_obj_get_y(a) + lv_obj_get_height(a));
        }
    }
}

TEST_CASE("drying station: sound is unknown until reported, then follows the report",
          "[drying_station]") {
    ds::Status s;
    REQUIRE(ds::apply_status(s, idle_station()));
    CHECK_FALSE(s.sound_known);

    REQUIRE(ds::apply_status(s, json{{"sound", true}}));
    CHECK(s.sound_known);
    CHECK(s.sound);

    // A delta without the key leaves it alone.
    REQUIRE(ds::apply_status(s, json{{"connected", true}}));
    CHECK(s.sound_known);
    CHECK(s.sound);

    REQUIRE(ds::apply_status(s, json{{"sound", false}}));
    CHECK(s.sound_known);
    CHECK_FALSE(s.sound);

    // Back to null: the settings are being read again.
    REQUIRE(ds::apply_status(s, json{{"sound", nullptr}}));
    CHECK_FALSE(s.sound_known);
}

TEST_CASE_METHOD(DryingStationFixture, "drying station panel: the Sound switch follows the station",
                 "[drying_station][panel]") {
    report(idle_station()); // no "sound" yet: null
    create_panel();
    lv_obj_t* row = widget("station_sound_row");
    lv_obj_t* sw = widget("sound_switch");

    // Unknown: no switch to flip.
    CHECK(int_of("drying_station_sound_known") == 0);
    CHECK(hidden(row));
    CHECK(lv_obj_has_state(sw, LV_STATE_DISABLED));

    report(json{{"sound", true}});
    CHECK(int_of("drying_station_sound_known") == 1);
    CHECK(int_of("drying_station_sound") == 1);
    CHECK_FALSE(hidden(row));
    CHECK_FALSE(lv_obj_has_state(sw, LV_STATE_DISABLED));
    CHECK(lv_obj_has_state(sw, LV_STATE_CHECKED));

    report(json{{"sound", false}});
    CHECK(int_of("drying_station_sound") == 0);
    CHECK_FALSE(lv_obj_has_state(sw, LV_STATE_CHECKED));

    report(json{{"sound", nullptr}});
    CHECK(hidden(row));
}

TEST_CASE_METHOD(DryingStationFixture, "drying station panel: the Sound switch sends VDS_SOUND",
                 "[drying_station][panel]") {
    json station = idle_station();
    station["sound"] = true;
    report(station);
    create_panel();
    lv_obj_t* sw = widget("sound_switch");
    REQUIRE(lv_obj_has_state(sw, LV_STATE_CHECKED));

    SECTION("off") {
        lv_obj_remove_state(sw, LV_STATE_CHECKED);
        lv_obj_send_event(sw, LV_EVENT_VALUE_CHANGED, nullptr);
        REQUIRE(api_.sent == std::vector<std::string>{"VDS_SOUND ENABLE=0"});
    }

    SECTION("on") {
        report(json{{"sound", false}});
        REQUIRE_FALSE(lv_obj_has_state(sw, LV_STATE_CHECKED));
        lv_obj_add_state(sw, LV_STATE_CHECKED);
        lv_obj_send_event(sw, LV_EVENT_VALUE_CHANGED, nullptr);
        REQUIRE(api_.sent == std::vector<std::string>{"VDS_SOUND ENABLE=1"});
    }

    SECTION("a refused change puts the switch back to what the station says") {
        api_.fail.insert("VDS_SOUND ENABLE=0");
        lv_obj_remove_state(sw, LV_STATE_CHECKED);
        lv_obj_send_event(sw, LV_EVENT_VALUE_CHANGED, nullptr);
        helix::ui::UpdateQueue::instance().drain();
        REQUIRE(api_.sent == std::vector<std::string>{"VDS_SOUND ENABLE=0"});
        CHECK(lv_obj_has_state(sw, LV_STATE_CHECKED));
    }
}
