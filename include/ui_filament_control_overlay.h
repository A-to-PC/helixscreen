// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "overlay_base.h"

#include <string>

namespace helix::ui {

/// Navigation shell for the filament panel's per-tool and per-heater controls.
/// The data and subjects belong to FilamentPanel; this owns only the widget tree
/// and its place on the overlay stack. The tree is rebuilt on every open so the
/// header names the tool or heater it was opened for.
class FilamentControlOverlay : public OverlayBase {
  public:
    explicit FilamentControlOverlay(const char* component) : component_(component) {}

    lv_obj_t* create(lv_obj_t* parent) override;
    const char* get_name() const override {
        return component_;
    }
    bool destroy_on_close() const override {
        return true;
    }

    /// Open with @p title in the header; a no-op while already open.
    void open(lv_obj_t* parent_screen, const std::string& title);

    /// True while this overlay sits anywhere on the navigation stack.
    [[nodiscard]] bool is_open() const;

  private:
    const char* component_;
    std::string title_;
};

} // namespace helix::ui
