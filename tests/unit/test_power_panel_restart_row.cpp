// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

/**
 * @file test_power_panel_restart_row.cpp
 * @brief The power panel's Restart Printer row opens its confirmation
 *
 * The row's XML callback was registered in setup(), which runs after the panel's
 * XML tree is built, so the row was created with nothing behind it: on a
 * Creator 5 Pro (23/12/2026) the row showed, took the tap and opened nothing.
 * The test builds the tree the way NavigationManager does (init_subjects(), then
 * the XML, then setup()) and taps the row.
 */

#include "ui_modal.h"
#include "ui_panel_power.h"

#include "../lvgl_ui_test_fixture.h"
#include "core/update_queue.h"
#include "helix-xml/src/xml/lv_xml.h"
#include "lvgl/lvgl.h"

#include <memory>

#include "../catch_amalgamated.hpp"

using namespace helix;
using namespace helix::ui;

namespace {

class PowerRestartRowFixture : public LVGLUITestFixture {
  public:
    PowerRestartRowFixture() {
        panel_ = std::make_unique<PowerPanel>(state(), nullptr);
        panel_->init_subjects();
        root_ = static_cast<lv_obj_t*>(lv_xml_create(test_screen(), "power_panel", nullptr));
        REQUIRE(root_ != nullptr);
    }
    ~PowerRestartRowFixture() override {
        while (lv_obj_t* top = Modal::get_top()) {
            Modal::hide(top);
            process_lvgl(500);
            UpdateQueue::instance().drain();
        }
        UpdateQueue::instance().drain();
        panel_.reset();
    }

    std::unique_ptr<PowerPanel> panel_;
    lv_obj_t* root_ = nullptr;
};

} // namespace

TEST_CASE_METHOD(PowerRestartRowFixture, "the power panel's Restart Printer row asks to confirm",
                 "[power][strata_power]") {
    panel_->setup(root_, test_screen());

    lv_obj_t* row = lv_obj_find_by_name(root_, "row_power_restart");
    REQUIRE(row != nullptr);
    REQUIRE(Modal::get_top() == nullptr);

    lv_obj_send_event(row, LV_EVENT_CLICKED, nullptr);
    UpdateQueue::instance().drain();
    process_lvgl(100);

    CHECK(Modal::get_top() != nullptr);
}
