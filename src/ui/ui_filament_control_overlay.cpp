// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui_filament_control_overlay.h"

#include "ui_nav_manager.h"

namespace helix::ui {

lv_obj_t* FilamentControlOverlay::create(lv_obj_t* parent) {
    const char* attrs[] = {"title", title_.c_str(), nullptr};
    return create_overlay_from_xml(parent, component_, attrs);
}

void FilamentControlOverlay::open(lv_obj_t* parent_screen, const std::string& title) {
    // Both overlays cover the panel they are opened from, so a second open
    // while one is showing has no surface to come from.
    if (is_open()) {
        return;
    }
    // The title is baked into the tree at create(); destroy_on_close() makes
    // every open build a fresh one.
    title_ = title;
    show(parent_screen);
}

bool FilamentControlOverlay::is_open() const {
    return overlay_root_ && !NavigationManager::is_destroyed() &&
           NavigationManager::instance().is_panel_in_stack(overlay_root_);
}

} // namespace helix::ui
