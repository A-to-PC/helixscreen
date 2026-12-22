// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "config.h"

namespace helix::strata {

// Strata (Creator 5 / 5 Pro): how many mm the Filament page's Load feeds into the head (Jason,
// 20/12/2026). Typed on the Filament page, kept in the screen's own settings, and sent as
// LOAD_FILAMENT LENGTH=. 130 mm is the firmware's own load (80 + 50 mm); 500 mm is Klipper's
// max_extrude_only_distance on the Creator 5 extruders.
inline constexpr const char* kLoadLengthPath = "/filament/strata_load_length";
inline constexpr int kLoadLengthDefault = 130;
inline constexpr int kLoadLengthMin = 1;
inline constexpr int kLoadLengthMax = 500;

inline bool load_length_valid(int mm) {
    return mm >= kLoadLengthMin && mm <= kLoadLengthMax;
}

inline int load_length() {
    Config* config = Config::get_instance();
    const int mm =
        config ? config->get<int>(kLoadLengthPath, kLoadLengthDefault) : kLoadLengthDefault;
    return load_length_valid(mm) ? mm : kLoadLengthDefault;
}

inline void set_load_length(int mm) {
    Config* config = Config::get_instance();
    if (config == nullptr || !load_length_valid(mm)) {
        return;
    }
    config->set<int>(kLoadLengthPath, mm);
    config->save();
}

} // namespace helix::strata
