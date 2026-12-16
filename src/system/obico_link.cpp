// Copyright (C) 2025-2026 356C LLC
// SPDX-License-Identifier: GPL-3.0-or-later

#include "system/obico_link.h"

#include "core/text_io.h"

namespace helix::obico {

namespace {

constexpr char kPrefix[] = "obico: ";

std::string strip_respond_prefix(const std::string& raw) {
    if (raw.rfind("// ", 0) == 0) {
        return raw.substr(3);
    }
    if (raw.rfind("echo: ", 0) == 0) {
        return raw.substr(6);
    }
    return raw;
}

bool starts_with(const std::string& s, const char* p) {
    return s.rfind(p, 0) == 0;
}

/// The first whitespace-delimited word of @p s from @p pos.
std::string word_at(const std::string& s, std::size_t pos) {
    const std::size_t end = s.find_first_of(" \t)", pos);
    return s.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
}

} // namespace

std::optional<LinkLine> parse_link_line(const std::string& raw) {
    std::string line = strip_respond_prefix(raw);
    if (!starts_with(line, kPrefix)) {
        return std::nullopt;
    }
    line = std::string(helix::text_io::trim(line.substr(sizeof(kPrefix) - 1)));

    LinkLine out;
    if (starts_with(line, "linked to ")) {
        out.kind = LinkLine::Kind::Linked;
        out.server = word_at(line, std::char_traits<char>::length("linked to "));
        return out.server.empty() ? std::nullopt : std::optional<LinkLine>(out);
    }
    if (starts_with(line, "linking to ")) {
        out.kind = LinkLine::Kind::Linking;
        out.server = word_at(line, std::char_traits<char>::length("linking to "));
        return out;
    }
    if (starts_with(line, "link failed:")) {
        out.kind = LinkLine::Kind::Failed;
        out.reason = std::string(
            helix::text_io::trim(line.substr(std::char_traits<char>::length("link failed:"))));
        return out;
    }
    if (starts_with(line, "not linked")) {
        out.kind = LinkLine::Kind::NotLinked;
        constexpr char kLast[] = "(last server ";
        const std::size_t at = line.find(kLast);
        if (at != std::string::npos) {
            out.server = word_at(line, at + sizeof(kLast) - 1);
        }
        return out;
    }
    return std::nullopt;
}

std::optional<std::string> sendable_server(const std::string& typed) {
    const std::string s(helix::text_io::trim(typed));
    if (s.empty()) {
        return std::nullopt;
    }
    for (const char c : s) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ';' || c == '#' ||
            c == '*' || c == '"' || c == '=' || static_cast<unsigned char>(c) < 0x20) {
            return std::nullopt;
        }
    }
    return s;
}

std::optional<std::string> sendable_code(const std::string& typed) {
    const std::string s(helix::text_io::trim(typed));
    if (s.size() != 6) {
        return std::nullopt;
    }
    for (const char c : s) {
        if (c < '0' || c > '9') {
            return std::nullopt;
        }
    }
    return s;
}

} // namespace helix::obico
