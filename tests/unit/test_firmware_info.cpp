// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

#include "system/firmware_info.h"

#include <string>

#include "../catch_amalgamated.hpp"

using helix::firmware_info::kMaxValueBytes;
using helix::firmware_info::parse;

TEST_CASE("a firmware info file gives every field", "[firmware_info]") {
    const auto info = parse("name=Example Firmware\n"
                            "version=1.2.0\n"
                            "build=20261216a\n"
                            "maker=Example Maker\n"
                            "url=https://example.com\n",
                            "/opt/fw/etc");
    CHECK(info.available());
    CHECK(info.name == "Example Firmware");
    CHECK(info.version == "1.2.0");
    CHECK(info.build == "20261216a");
    CHECK(info.maker == "Example Maker");
    CHECK(info.url == "https://example.com");
}

TEST_CASE("comments, blanks, quotes, CRLF and unknown keys are tolerated", "[firmware_info]") {
    const auto info = parse("# a comment\r\n"
                            "\r\n"
                            "  NAME = \"Quoted Name\"  \r\n"
                            "version='2.0'\r\n"
                            "colour=blue\r\n"
                            "no equals sign here\r\n",
                            "");
    CHECK(info.name == "Quoted Name");
    CHECK(info.version == "2.0");
    CHECK(info.build.empty());
}

TEST_CASE("image paths resolve against the file's folder unless absolute", "[firmware_info]") {
    const auto info = parse("name=X\nlogo=branding/logo.bin\ntag=/abs/tag.bin\n", "/opt/fw/etc");
    CHECK(info.logo == "/opt/fw/etc/branding/logo.bin");
    CHECK(info.tag == "/abs/tag.bin");

    CHECK(parse("name=X\nlogo=a.bin\n", "/").logo == "/a.bin");
}

TEST_CASE("a file without a name describes no firmware", "[firmware_info]") {
    CHECK_FALSE(parse("version=1.0\nmaker=Someone\n", "").available());
    CHECK_FALSE(parse("", "").available());
}

TEST_CASE("an overlong value is cut on a UTF-8 boundary", "[firmware_info]") {
    // Two-byte characters, so an even cut and an odd limit cannot both land cleanly.
    std::string value;
    while (value.size() <= kMaxValueBytes) {
        value += "\xc3\xa9"; // é
    }
    const auto info = parse("name=" + value + "\n", "");
    REQUIRE(info.name.size() <= kMaxValueBytes);
    CHECK(info.name.size() % 2 == 0);
    CHECK(info.name.size() >= kMaxValueBytes - 1);
}
