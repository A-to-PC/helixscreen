// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

/**
 * @file obico_link.h
 * @brief The console contract between Settings > Obico and a firmware's Obico link tool
 *
 * A firmware that runs the Obico agent (moonraker-obico) on the printer can let
 * this screen link it to an Obico server by declaring three macros:
 * HELIX_OBICO_LINK_CMD (sent as `<cmd> SERVER=<address> CODE=<6 digits>`),
 * HELIX_OBICO_UNLINK_CMD and HELIX_OBICO_STATUS_CMD. Each answers on the console
 * with lines that start "obico: " -- see docs/devel/ENVIRONMENT_VARIABLES.md.
 *
 * Pure functions, no LVGL, so the contract is unit-tested on its own.
 */

#pragma once

#include <optional>
#include <string>

namespace helix::obico {

/// One "obico: ..." console line, understood.
struct LinkLine {
    enum class Kind {
        Linked,    ///< "obico: linked to <url>[ (agent ...)]"
        NotLinked, ///< "obico: not linked[ (last server <url>)]"
        Linking,   ///< "obico: linking to <url> ..."
        Failed,    ///< "obico: link failed: <reason>"
    };
    Kind kind = Kind::NotLinked;
    /// The server URL the line names, or empty.
    std::string server;
    /// For Failed, the reason as the firmware worded it.
    std::string reason;
};

/// Parse one console line, with or without Klipper's "// " or "echo: " respond
/// prefix. nullopt for anything that is not an obico status line.
std::optional<LinkLine> parse_link_line(const std::string& raw);

/// Trimmed server address if it can be sent as a single gcode parameter value:
/// non-empty, no whitespace, and nothing Klipper's command parser treats as
/// special (';', '#', '*', '"', '='). nullopt otherwise. The firmware decides
/// whether it is a usable address; this only guards the command line.
std::optional<std::string> sendable_server(const std::string& typed);

/// Trimmed code if it is exactly six ASCII digits, nullopt otherwise.
std::optional<std::string> sendable_code(const std::string& typed);

} // namespace helix::obico
