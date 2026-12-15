// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

/**
 * @file ui_settings_updates.h
 * @brief Updates settings overlay - update channel, check, install, and the
 *        firmware-managed / cannot-install notices
 *
 * Also owns the update download modal, which the "New Version Available"
 * notification opens without this overlay ever being shown.
 *
 * @pattern Overlay (lazy init)
 * @threading Main thread only
 *
 * @see UpdateChecker for update logic
 */

#pragma once

#include "ui_widget_ref.h"

#include "core/observer_factory.h"
#include "core/static_panel_registry.h"
#include "lvgl/lvgl.h"
#include "overlay_base.h"

#include <string>

namespace helix::settings {

class UpdatesSettingsOverlay : public OverlayBase {
  public:
    const char* get_name() const override {
        return "Updates";
    }
    const char* xml_component() const override {
        return "settings_updates_overlay";
    }

    ~UpdatesSettingsOverlay() override;

    void register_callbacks() override;
    void on_activate() override;

    /**
     * @brief Send the firmware-declared update macro (check or install)
     *
     * The command comes from HELIX_FIRMWARE_UPDATE_CHECK_CMD /
     * HELIX_FIRMWARE_UPDATE_INSTALL_CMD; a no-op when that command is empty.
     * The firmware reports through the console ("check: ..." / "install: ..."
     * lines), which land in the row's status subject. Install is refused while
     * a print holds the machine. Main thread only.
     */
    void send_firmware_update_cmd(bool install);

    /**
     * @brief Ask before installing the waiting firmware update
     *
     * The confirm the Install row raises, also reached from the notification
     * bell; Install sends send_firmware_update_cmd(true). Main thread only.
     */
    void confirm_firmware_install();

    /**
     * @brief Set the firmware's automatic update check on or off
     *
     * Sends HELIX_FIRMWARE_UPDATE_AUTOCHECK_CMD with ENABLE=0/1 and keeps the
     * toggle subject consistent with the switch the user just flipped; a send
     * the printer refuses puts the switch back and toasts why. Main thread.
     */
    void send_firmware_autocheck(bool enabled);

    /**
     * @brief Point both Update Channel rows at the channel the updater is using
     *
     * settings_updates_overlay.xml carries a Stable/Beta row and a Stable/Beta/Dev
     * row. Neither binds its selection to update_channel, because a row must show
     * the *effective* channel rather than the stored one: Dev needs beta features,
     * so a locked install runs on Stable while /update/channel still reads Dev,
     * and the two-entry row has no index that renders a stored Dev at all.
     *
     * A row with too few options for the value is left alone rather than clamped,
     * since LVGL would render Dev's index 2 as Beta on the two-entry row.
     *
     * Both the tree and the channel are parameters so this is testable without
     * an overlay instance, a Config, or an UpdateChecker.
     *
     * @param root Overlay root to search, or nullptr for a no-op
     * @param effective_channel Channel index to show (UpdateChannel's enumerators)
     */
    static void sync_update_channel_rows(lv_obj_t* root, int effective_channel);

    // When start_immediately is true, skip the Confirming state and begin the
    // download directly: the user already confirmed on the "New Version
    // Available" notification modal.
    void show_update_download_modal(bool start_immediately = false);
    void hide_update_download_modal();

  private:
    /// Brings the download dialog back for an error reported after a backdrop
    /// tap, ESC or a modal-stack sweep closed it. The worker outlives the
    /// dialog, and update_download_modal is the only view of download_status,
    /// so without this a failed update leaves nothing on screen
    /// (prestonbrown/helixscreen#1727).
    void on_download_status(int status);

    /// Mirror the firmware's "check:" / "install:" console lines into the row
    /// status subjects. Registered on the first send and kept while this object
    /// lives: the firmware's updater reports asynchronously, after the macro's
    /// own RPC has already succeeded, and an install's final line can arrive
    /// after the user has navigated away.
    void subscribe_firmware_console();
    void unsubscribe_firmware_console();
    /// Main thread. Strips Klipper's "// " / "echo: " prefixes and routes a
    /// recognised status line to SettingsPanel::set_firmware_update_status().
    void on_firmware_console_line(const std::string& raw);

    helix::ui::WidgetRef update_download_modal_;
    /// Set by hide_update_download_modal(): the user's own Cancel/Close, which
    /// an error arriving afterwards must not override.
    bool download_modal_closed_by_user_ = false;
    ObserverGuard download_status_observer_;
    bool fw_console_subscribed_ = false;
};

inline UpdatesSettingsOverlay& get_updates_settings_overlay() {
    return lazy_global<UpdatesSettingsOverlay>("UpdatesSettingsOverlay");
}

} // namespace helix::settings
