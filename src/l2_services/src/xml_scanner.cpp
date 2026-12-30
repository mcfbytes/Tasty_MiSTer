// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/xml_scanner.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <string_view>

#include "svc/xml_space.h"

namespace mister::svc::xml {

namespace {
constexpr std::string_view kCommentOpen = "!--";
constexpr std::string_view kCommentClose = "-->";

struct Entity {
    char ch;
    std::string_view spelling;
};

constexpr std::array<Entity, 5> kEntities{{
    {'<', "&lt;"},
    {'>', "&gt;"},
    {'"', "&quot;"},
    {'\'', "&apos;"},
    {'&', "&amp;"},
}};

Entity entity_at(std::string_view rest) noexcept {
    for (const Entity& e : kEntities)
        if (rest.starts_with(e.spelling))
            return e;
    return Entity{rest.front(), rest.substr(0, 1)};
}
}

bool XmlScanner::skip_markup() noexcept {
    if (xml_.compare(pos_, kCommentOpen.size(), kCommentOpen) == 0) {
        const std::size_t end = xml_.find(kCommentClose, pos_ + kCommentOpen.size());
        if (end == std::string_view::npos)
            return false;
        pos_ = end + kCommentClose.size();
        return true;
    }
    const std::size_t end = xml_.find('>', pos_);
    if (end == std::string_view::npos)
        return false;
    pos_ = end + 1;
    return true;
}

void XmlScanner::decode_values_(std::span<Attr> attrs) noexcept {
    std::size_t need = 0;
    for (const Attr& a : attrs)
        if (a.value.find('&') != std::string_view::npos)
            need += a.value.size();
    if (need == 0)
        return;
    decoded_.clear();
    decoded_.reserve(need);
    for (Attr& a : attrs) {
        if (a.value.find('&') == std::string_view::npos)
            continue;
        const std::size_t at = decoded_.size();
        for (std::string_view rest = a.value; !rest.empty();) {
            const Entity e = entity_at(rest);
            decoded_.push_back(e.ch);
            rest.remove_prefix(e.spelling.size());
        }
        a.value = std::string_view{decoded_}.substr(at);
    }
}

std::optional<Token> XmlScanner::next_token() noexcept {
    for (;;) {
        const std::size_t lt = xml_.find('<', pos_);
        if (lt == std::string_view::npos) {

            return std::nullopt;
        }

        if (lt > pos_) {
            Token t;
            t.kind = Token::Kind::Text;
            t.text = xml_.substr(pos_, lt - pos_);
            pos_ = lt;
            return t;
        }
        pos_ = lt + 1;
        if (pos_ >= xml_.size())
            return std::nullopt;

        if (xml_[pos_] == '!' || xml_[pos_] == '?') {
            if (!skip_markup())
                return std::nullopt;
            Token t;
            t.kind = Token::Kind::Markup;
            t.tag = Tag{};
            return t;
        }

        Tag tag{};
        tag.closing = (xml_[pos_] == '/');
        if (tag.closing)
            ++pos_;

        const std::size_t name_start = pos_;
        while (
            pos_ < xml_.size() && !is_space(xml_[pos_]) && xml_[pos_] != '>' && xml_[pos_] != '/') {
            ++pos_;
        }
        tag.name = xml_.substr(name_start, pos_ - name_start);
        if (tag.name.empty())
            return std::nullopt;

        std::size_t filled = 0;
        for (;;) {
            while (pos_ < xml_.size() && is_space(xml_[pos_]))
                ++pos_;
            if (pos_ >= xml_.size())
                return std::nullopt;
            if (xml_[pos_] == '>') {
                ++pos_;
                break;
            }
            if (xml_[pos_] == '/') {
                ++pos_;
                if (pos_ < xml_.size() && xml_[pos_] == '>')
                    ++pos_;
                tag.self_closing = true;
                break;
            }
            const std::size_t an = pos_;
            while (pos_ < xml_.size()
                   && !is_space(xml_[pos_])
                   && xml_[pos_] != '='
                   && xml_[pos_] != '>'
                   && xml_[pos_] != '/') {
                ++pos_;
            }
            const std::string_view name = xml_.substr(an, pos_ - an);
            while (pos_ < xml_.size() && is_space(xml_[pos_]))
                ++pos_;
            if (pos_ >= xml_.size() || xml_[pos_] != '=')
                continue;
            ++pos_;
            while (pos_ < xml_.size() && is_space(xml_[pos_]))
                ++pos_;
            if (pos_ >= xml_.size())
                return std::nullopt;
            const char quote = xml_[pos_];
            if (quote != '"' && quote != '\'')
                continue;
            ++pos_;
            const std::size_t vs = pos_;
            while (pos_ < xml_.size() && xml_[pos_] != quote)
                ++pos_;
            if (pos_ >= xml_.size())
                return std::nullopt;
            const std::string_view value = xml_.substr(vs, pos_ - vs);
            ++pos_;
            if (name.empty())
                continue;
            if (filled < kMaxAttrs) {
                attrs_[filled++] = Attr{name, value};
            } else if (tag.attrs_dropped != std::numeric_limits<std::uint8_t>::max()) {
                ++tag.attrs_dropped;
            }
        }
        decode_values_(std::span<Attr>{attrs_.data(), filled});
        tag.attrs = std::span<const Attr>{attrs_.data(), filled};
        Token t;
        t.kind = tag.closing ? Token::Kind::End : Token::Kind::Start;
        t.tag = tag;
        return t;
    }
}

std::optional<Tag> XmlScanner::next_tag() noexcept {
    while (const auto t = next_token()) {
        if (t->kind == Token::Kind::Text || t->kind == Token::Kind::Markup)
            continue;
        return t->tag;
    }
    return std::nullopt;
}

}
