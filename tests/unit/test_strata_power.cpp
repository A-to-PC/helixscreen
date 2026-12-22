// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../include/strata_power.h"

#include "../catch_amalgamated.hpp"
#include "hv/json.hpp"

using json = nlohmann::json;
using helix::strata_power::Info;
using helix::strata_power::off_needs_print_warning;
using helix::strata_power::parse_info;

// The reply Strata's strata_power Moonraker component gives (measured on a
// Creator 5 Pro, 22/12/2026, through /server/jsonrpc).
TEST_CASE("strata_power info names the printer's own device", "[power][strata_power]") {
    Info info = parse_info(json::parse(
        R"({"jsonrpc":"2.0","result":{"device":"Printer","can_restart":true,"restarting":false},"id":1})"));
    CHECK(info.device == "Printer");
    CHECK(info.can_restart);
}

TEST_CASE("strata_power info: anything unexpected means not set up", "[power][strata_power]") {
    CHECK_FALSE(parse_info(json::parse(R"({"error":{"code":-32601,"message":"Method not found"}})"))
                    .can_restart);
    CHECK_FALSE(parse_info(json::parse(R"({"result":null})")).can_restart);
    CHECK_FALSE(
        parse_info(json::parse(R"({"result":{"device":null,"can_restart":true}})")).can_restart);
    CHECK_FALSE(
        parse_info(json::parse(R"({"result":{"device":"","can_restart":true}})")).can_restart);
    CHECK_FALSE(parse_info(json::parse(R"({"result":{"device":"Printer","can_restart":"yes"}})"))
                    .can_restart);
    CHECK(parse_info(json::parse(R"([1,2])")).device.empty());
}

TEST_CASE("Only the printer's own device warns before Off, and only during a job",
          "[power][strata_power]") {
    Info info;
    info.device = "Printer";
    info.can_restart = true;
    CHECK(off_needs_print_warning("Printer", info, true));
    CHECK_FALSE(off_needs_print_warning("Printer", info, false));
    CHECK_FALSE(off_needs_print_warning("LED Lights", info, true));
    CHECK_FALSE(off_needs_print_warning("Printer", Info{}, true));
}
