// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

#include "system/obico_link.h"

#include "../catch_amalgamated.hpp"

using helix::obico::LinkLine;
using helix::obico::parse_link_line;
using helix::obico::sendable_code;
using helix::obico::sendable_server;

TEST_CASE("a linked line gives the server", "[obico]") {
    auto l = parse_link_line("// obico: linked to http://172.16.0.10:3334 (agent running)");
    REQUIRE(l);
    CHECK(l->kind == LinkLine::Kind::Linked);
    CHECK(l->server == "http://172.16.0.10:3334");

    l = parse_link_line("obico: linked to https://app.obico.io");
    REQUIRE(l);
    CHECK(l->server == "https://app.obico.io");
}

TEST_CASE("not linked, with and without the last server", "[obico]") {
    auto l = parse_link_line("// obico: not linked");
    REQUIRE(l);
    CHECK(l->kind == LinkLine::Kind::NotLinked);
    CHECK(l->server.empty());

    l = parse_link_line("echo: obico: not linked (last server http://10.0.0.5:3334)");
    REQUIRE(l);
    CHECK(l->kind == LinkLine::Kind::NotLinked);
    CHECK(l->server == "http://10.0.0.5:3334");
}

TEST_CASE("a failure carries the firmware's reason", "[obico]") {
    auto l = parse_link_line(
        "// obico: link failed: the code was not accepted -- it may have expired");
    REQUIRE(l);
    CHECK(l->kind == LinkLine::Kind::Failed);
    CHECK(l->reason == "the code was not accepted -- it may have expired");
}

TEST_CASE("the in-progress line is recognised", "[obico]") {
    auto l = parse_link_line("// obico: linking to http://10.0.0.5:3334 ...");
    REQUIRE(l);
    CHECK(l->kind == LinkLine::Kind::Linking);
    CHECK(l->server == "http://10.0.0.5:3334");
}

TEST_CASE("other console lines are not obico status", "[obico]") {
    CHECK_FALSE(parse_link_line("// check: up to date"));
    CHECK_FALSE(parse_link_line("// Obico is_linked: True"));
    CHECK_FALSE(parse_link_line("anvil_obico_link: exited 1"));
    CHECK_FALSE(parse_link_line("// obico: something new"));
    CHECK_FALSE(parse_link_line("// obico: linked to "));
    CHECK_FALSE(parse_link_line(""));
}

TEST_CASE("a server address is sendable when it is one clean word", "[obico]") {
    CHECK(sendable_server("  172.16.0.10:3334 ") == std::string("172.16.0.10:3334"));
    CHECK(sendable_server("https://app.obico.io") == std::string("https://app.obico.io"));
    CHECK_FALSE(sendable_server(""));
    CHECK_FALSE(sendable_server("   "));
    CHECK_FALSE(sendable_server("10.0.0.5 3334"));
    CHECK_FALSE(sendable_server("host;M112"));
    CHECK_FALSE(sendable_server("host#x"));
    CHECK_FALSE(sendable_server("a=b"));
    CHECK_FALSE(sendable_server("\"quoted\""));
}

TEST_CASE("a code is sendable when it is six digits", "[obico]") {
    CHECK(sendable_code(" 123456 ") == std::string("123456"));
    CHECK_FALSE(sendable_code("12345"));
    CHECK_FALSE(sendable_code("1234567"));
    CHECK_FALSE(sendable_code("12a456"));
    CHECK_FALSE(sendable_code(""));
}
