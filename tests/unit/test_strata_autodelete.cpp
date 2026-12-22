// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../include/strata_autodelete.h"

#include "../catch_amalgamated.hpp"
#include "hv/json.hpp"

using json = nlohmann::json;
using helix::strata_autodelete::parse_status;

// The reply Strata's strata_autodelete Moonraker component gives (measured on
// a Creator 5 Pro, 22/12/2026).
TEST_CASE("strata_autodelete status reads the switch", "[storage][strata_autodelete]") {
    auto off = parse_status(json::parse(
        R"({"result":{"enabled":false,"days":30.0,"last_run":0.0,"last_deleted":[]}})"));
    CHECK(off.available);
    CHECK_FALSE(off.enabled);
    auto on = parse_status(json::parse(R"({"result":{"enabled":true,"days":30.0}})"));
    CHECK(on.available);
    CHECK(on.enabled);
}

TEST_CASE("strata_autodelete status: anything unexpected means not available",
          "[storage][strata_autodelete]") {
    CHECK_FALSE(
        parse_status(json::parse(R"({"error":{"code":404,"message":"Not Found"}})")).available);
    CHECK_FALSE(parse_status(json::parse(R"({"result":null})")).available);
    CHECK_FALSE(parse_status(json::parse(R"({"result":{"enabled":"yes"}})")).available);
    CHECK_FALSE(parse_status(json::parse(R"({"result":{}})")).available);
    CHECK_FALSE(parse_status(json::parse(R"("x")")).available);
}
