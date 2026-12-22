// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <string>

#include "hv/json.hpp"

/// Printer power through a network power switch, on Strata firmware.
///
/// Moonraker's own [power <name>] device gives On and Off; Strata's
/// strata_power Moonraker component adds Restart (the switch turns its outlet
/// off for a time and back on by itself) and names which power device is the
/// printer's own. Jason, 22/12/2026: Off and Restart are allowed during a
/// print, with a warning first; On always works.
namespace helix::strata_power {

struct Info {
    bool can_restart = false;
    std::string device; ///< the printer's own power device; "" when not set up
};

/// Parse a machine.strata_power.info reply. Anything unexpected parses to "not
/// set up" rather than throwing: the reply comes off the network.
inline Info parse_info(const nlohmann::json& resp) {
    Info info;
    if (!resp.is_object() || !resp.contains("result") || !resp["result"].is_object()) {
        return info;
    }
    const auto& r = resp["result"];
    if (r.contains("device") && r["device"].is_string()) {
        info.device = r["device"].get<std::string>();
    }
    if (r.contains("can_restart") && r["can_restart"].is_boolean()) {
        info.can_restart = r["can_restart"].get<bool>();
    }
    if (info.device.empty()) {
        info.can_restart = false;
    }
    return info;
}

/// Does switching @p device off need the print warning first? Only the
/// printer's own device, and only while a job holds the machine.
inline bool off_needs_print_warning(const std::string& device, const Info& info, bool job_running) {
    return job_running && !info.device.empty() && device == info.device;
}

} // namespace helix::strata_power

namespace helix::ui {

/// Ask Moonraker for strata_power's info. @p done runs on whichever thread the
/// reply arrives on (the WebSocket thread, or the caller's when there is no
/// connection): callers marshal it, e.g. through a LifetimeToken. A printer
/// without the component, or a failed call, gives Info{}.
void query_strata_power(std::function<void(const helix::strata_power::Info&)> done);

/// Confirm, then restart the printer through its network power switch. The
/// message warns when a print holds the machine. Main thread.
void confirm_power_restart();

/// The warning before the printer's own power device is switched off during a
/// print. @p on_confirm runs on Power Off; @p on_cancel on Cancel or any other
/// close. Main thread.
void confirm_printer_power_off(std::function<void()> on_confirm, std::function<void()> on_cancel);

} // namespace helix::ui
