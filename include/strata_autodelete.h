// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "hv/json.hpp"

/// Deleting uploaded files never printed once they are 30 days old, on Strata
/// firmware: the strata_autodelete Moonraker component does the work, OFF
/// until the owner turns it on (Jason, 21/12/2026: "delete models older then
/// 30days not printed on/off toggle"; 22/12/2026: ships off). The switch is on
/// the Storage screen.
namespace helix::strata_autodelete {

struct Status {
    bool available = false; ///< the printer has the component
    bool enabled = false;
};

/// Parse a server.strata_autodelete.status (or .settings) reply. Anything
/// unexpected parses to "not available" rather than throwing.
inline Status parse_status(const nlohmann::json& resp) {
    Status st;
    if (!resp.is_object() || !resp.contains("result") || !resp["result"].is_object()) {
        return st;
    }
    const auto& r = resp["result"];
    if (!r.contains("enabled") || !r["enabled"].is_boolean()) {
        return st;
    }
    st.available = true;
    st.enabled = r["enabled"].get<bool>();
    return st;
}

} // namespace helix::strata_autodelete
