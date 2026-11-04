// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

/**
 * @file test_filament_manage_row_controls.cpp
 * @brief The filament panel is organised by tool: one card per tool, the
 * machine-wide heaters beside them, and the spool card only for a printer whose
 * single source is an external spool.
 */

#include "ui_ams_mini_status.h"
#include "ui_panel_filament.h"

#include "../lvgl_test_fixture.h"
#include "../lvgl_ui_test_fixture.h"
#include "../test_helpers/filament_panel_test_access.h"
#include "ams_state.h"
#include "ams_types.h"
#include "printer_discovery.h"
#include "tool_state.h"

#include <algorithm>
#include <lvgl.h>
#include <memory>
#include <string>
#include <vector>

#include "../catch_amalgamated.hpp"

using namespace helix;
using TA = helix::ui::FilamentPanelTestAccess;

namespace {

/// Builds the real FilamentPanel over the real filament_panel.xml so the
/// visibility assertions read the same widgets production shows.
struct ManageRowHarness {
    LVGLUITestFixture& fx;
    std::unique_ptr<FilamentPanel> panel;
    lv_obj_t* root = nullptr;

    /// @param extruder_heaters Klipper extruder objects the printer reports.
    ///        Two or more with no [tool N] object is a plain multi-extruder
    ///        machine, which ToolState turns into one tool per heater.
    /// @param ams_type Value of the ams_type subject; 0 means no backend.
    ManageRowHarness(LVGLUITestFixture& f, const std::vector<std::string>& extruder_heaters,
                     AmsType ams_type)
        : fx(f) {
        ToolState::instance().init_subjects(true);
        AmsState::instance().init_subjects(true);
        AmsState::instance().clear_backends();

        nlohmann::json objects = nlohmann::json::array();
        for (const auto& h : extruder_heaters) {
            objects.push_back(h);
        }
        objects.push_back("heater_bed");
        objects.push_back("fan");
        objects.push_back("gcode_move");

        helix::PrinterDiscovery hw;
        hw.parse_objects(objects);
        ToolState::instance().init_tools(hw);

        lv_subject_set_int(AmsState::instance().get_ams_type_subject(), static_cast<int>(ams_type));

        panel = std::make_unique<FilamentPanel>(fx.state(), fx.api());
        panel->init_subjects();

        root = static_cast<lv_obj_t*>(lv_xml_create(fx.test_screen(), "filament_panel", nullptr));
        REQUIRE(root != nullptr);
        panel->setup(root, fx.test_screen());
        fx.process_lvgl(30);
    }

    ~ManageRowHarness() {
        panel.reset();
        AmsState::instance().clear_backends();
    }

    [[nodiscard]] lv_obj_t* find(const char* name) const {
        return lv_obj_find_by_name(root, name);
    }

    [[nodiscard]] bool hidden(const char* name) const {
        lv_obj_t* obj = lv_obj_find_by_name(root, name);
        REQUIRE(obj != nullptr);
        return lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
};

} // namespace

TEST_CASE_METHOD(LVGLUITestFixture, "Filament panel: one tool card per tool",
                 "[filament][ui][tool]") {
    ManageRowHarness h(*this, {"extruder", "extruder1"}, AmsType::NONE);

    REQUIRE(ToolState::instance().is_multi_tool());
    CHECK(h.find("tool_chip_0") != nullptr);
    CHECK(h.find("tool_chip_1") != nullptr);
    CHECK(h.find("tool_chip_2") == nullptr);
    // A plain multi-extruder machine: every tool has its card, so there is no
    // external spool card to show, and no backend for Materials to manage.
    CHECK(h.hidden("spool_card"));
    CHECK(h.hidden("btn_manage_slots"));
}

TEST_CASE_METHOD(LVGLUITestFixture, "Filament panel: single tool with AMS gets Materials",
                 "[filament][ui][tool]") {
    ManageRowHarness h(*this, {"extruder"}, AmsType::AFC);

    REQUIRE_FALSE(ToolState::instance().is_multi_tool());
    CHECK(h.find("tool_chip_0") != nullptr);
    CHECK_FALSE(h.hidden("btn_manage_slots"));
    CHECK(h.hidden("spool_card"));
}

TEST_CASE_METHOD(LVGLUITestFixture,
                 "Filament panel: single tool without AMS shows its external spool",
                 "[filament][ui][tool]") {
    ManageRowHarness h(*this, {"extruder"}, AmsType::NONE);

    CHECK_FALSE(h.hidden("spool_card"));
    CHECK_FALSE(h.hidden("external_spool_row"));
    CHECK(h.hidden("btn_manage_slots"));
}

TEST_CASE_METHOD(LVGLUITestFixture, "Cool Down stays available with every nozzle cold",
                 "[filament][ui][cooldown]") {
    ManageRowHarness h(*this, {"extruder", "extruder1"}, AmsType::NONE);

    lv_obj_t* cooldown = h.find("btn_cooldown");
    REQUIRE(cooldown != nullptr);
    // Cool Down turns off every heater; on a tool changer another head can be
    // hot while the selected one is cold, so it never greys out.
    h.fx.process_lvgl(30);
    CHECK_FALSE(lv_obj_has_flag(cooldown, LV_OBJ_FLAG_HIDDEN));
    CHECK_FALSE(lv_obj_has_state(cooldown, LV_STATE_DISABLED));
}

TEST_CASE_METHOD(LVGLUITestFixture, "Filament panel selection follows the mounted tool",
                 "[filament][ui][tool]") {
    ManageRowHarness h(*this, {"extruder", "extruder1"}, AmsType::NONE);
    REQUIRE(TA::selected_tool(*h.panel) == 0);
    CHECK(TA::bound_nozzle_heater(*h.panel) == "extruder");

    lv_subject_set_int(ToolState::instance().get_active_tool_subject(), 1);
    h.fx.process_lvgl(30);
    CHECK(TA::selected_tool(*h.panel) == 1);
    CHECK(TA::bound_nozzle_heater(*h.panel) == "extruder1");
    lv_subject_t* has_tool = lv_xml_get_subject(nullptr, "filament_has_tool");
    REQUIRE(has_tool != nullptr);
    CHECK(lv_subject_get_int(has_tool) == 1);

    // A park leaves no tool on the carriage: nothing is selected, and the
    // nozzle reading says so rather than showing the parked tool's.
    lv_subject_set_int(ToolState::instance().get_active_tool_subject(), -1);
    h.fx.process_lvgl(30);
    CHECK(TA::selected_tool(*h.panel) == -1);
    CHECK(lv_subject_get_int(has_tool) == 0);
    lv_subject_t* nozzle = lv_xml_get_subject(nullptr, "filament_nozzle_current");
    REQUIRE(nozzle != nullptr);
    CHECK(std::string(lv_subject_get_string(nozzle)) == "—");
}

TEST_CASE_METHOD(LVGLUITestFixture, "Filament panel stacks tools over heaters in portrait",
                 "[filament][ui][portrait]") {
    lv_subject_t* portrait = lv_xml_get_subject(nullptr, "ui_is_portrait");
    REQUIRE(portrait != nullptr);
    lv_subject_set_int(portrait, 0);
    ManageRowHarness h(*this, {"extruder", "extruder1"}, AmsType::AFC);

    lv_obj_t* body = h.find("body_row");
    REQUIRE(body != nullptr);
    CHECK(lv_obj_get_style_flex_flow(body, LV_PART_MAIN) == LV_FLEX_FLOW_ROW);

    lv_subject_set_int(portrait, 1);
    h.fx.process_lvgl(30);
    CHECK(lv_obj_get_style_flex_flow(body, LV_PART_MAIN) == LV_FLEX_FLOW_COLUMN);
    // The footer is rebuilt for the orientation; the panel's buttons survive it.
    CHECK(h.find("btn_cooldown") != nullptr);
    CHECK(h.find("btn_manage_slots") != nullptr);

    lv_subject_set_int(portrait, 0);
    h.fx.process_lvgl(30);
    CHECK(lv_obj_get_style_flex_flow(body, LV_PART_MAIN) == LV_FLEX_FLOW_ROW);
}

namespace {

/// Every descendant of @p root whose name starts with one of @p prefixes.
void collect_prefixed(lv_obj_t* root, const std::vector<std::string>& prefixes,
                      std::vector<lv_obj_t*>& out) {
    for (uint32_t i = 0; i < lv_obj_get_child_count(root); ++i) {
        lv_obj_t* child = lv_obj_get_child(root, static_cast<int32_t>(i));
        const char* name = lv_obj_get_name(child);
        if (name) {
            const std::string n = name;
            for (const auto& prefix : prefixes) {
                if (n.rfind(prefix, 0) == 0) {
                    out.push_back(child);
                    break;
                }
            }
        }
        collect_prefixed(child, prefixes, out);
    }
}

} // namespace

TEST_CASE_METHOD(LVGLUITestFixture, "Tool overlay nozzle heat controls dim while heat is blocked",
                 "[filament][ui][indx][heat]") {
    ManageRowHarness h(*this, {"extruder"}, AmsType::NONE);
    lv_subject_t* blocked = AmsState::instance().get_nozzle_heat_blocked_subject();

    const char* attrs[] = {"title", "T0", nullptr};
    auto* overlay =
        static_cast<lv_obj_t*>(lv_xml_create(test_screen(), "filament_tool_overlay", attrs));
    REQUIRE(overlay != nullptr);
    std::vector<lv_obj_t*> controls;
    collect_prefixed(overlay, {"sheet_preset_", "btn_primary"}, controls);
    // Four presets and Heat.
    REQUIRE(controls.size() == 5);

    lv_subject_set_int(blocked, 1);
    process_lvgl(30);
    for (lv_obj_t* obj : controls) {
        CAPTURE(lv_obj_get_name(obj));
        CHECK(lv_obj_get_style_opa(obj, LV_PART_MAIN) < LV_OPA_COVER);
    }
    lv_subject_set_int(blocked, 0);
    process_lvgl(30);
    for (lv_obj_t* obj : controls) {
        CAPTURE(lv_obj_get_name(obj));
        CHECK(lv_obj_get_style_opa(obj, LV_PART_MAIN) == LV_OPA_COVER);
    }
    lv_obj_delete(overlay);
}
