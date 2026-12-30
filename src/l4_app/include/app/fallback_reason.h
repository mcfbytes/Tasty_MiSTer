// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "app/core_notice.h"
#include "cores/load_notice.h"
#include "infra/decimal_text.h"
#include "infra/error.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"

namespace mister::app {

enum class GivenUp : std::uint8_t { AtStart, Running };

class FallbackReason {
    TASTY_SEAT_RESIDENT(Main);

public:
    void remember(std::string_view path, Errc why, GivenUp when) noexcept {
        TASTY_SEAT_BODY(FallbackReason);
        const std::string_view lead = when == GivenUp::Running ? kStopped : kNotStarted;
        Text text{};
        append_name_(text, name_of_(path), kLineCols - lead.size());
        (void)text.append(lead);
        (void)text.append("\n");
        append_phrase_(text, why);
        held_ = text;
    }

    void forget() noexcept {
        TASTY_SEAT_BODY(FallbackReason);
        held_.reset();
    }

    [[nodiscard]] std::optional<CoreNotice> take(proto::BindGeneration gen) noexcept {
        TASTY_SEAT_BODY(FallbackReason);
        if (!held_)
            return std::nullopt;
        std::optional<CoreNotice> told = CoreNotice::of(
            {.text = held_->view(), .hold = cores::NoticeHold::Error},
            gen
        );
        if (told)
            told->over = cores::NoticeOver::Menu;
        held_.reset();
        return told;
    }

private:
    static constexpr std::size_t kLineCols = 30;
    static constexpr std::size_t kDateDigits = 8;
    static constexpr std::string_view kNotStarted = " did not start:";
    static constexpr std::string_view kStopped = " stopped:";
    static constexpr std::string_view kCut = "..";
    static constexpr std::string_view kUnnamed = "The core";
    using Text = FixedStr<2 * kLineCols + 2, StrFit::Clip>;

    struct Phrase {
        Errc why;
        std::string_view text;
    };

    static constexpr std::array kPhrases{
        Phrase{Errc::timeout, "the core did not answer"},
        Phrase{Errc::spi_timeout, "the core did not answer"},
        Phrase{Errc::bad_format, "a file is not usable"},
        Phrase{Errc::io, "a file could not be read"},
        Phrase{Errc::not_found, "a file was not found"},
        Phrase{Errc::bridge_state, "the core stopped taking data"},
        Phrase{Errc::negotiation, "the core's reply was wrong"},
        Phrase{Errc::bad_confstr, "the core's reply was wrong"},
        Phrase{Errc::would_block, "the system was too busy"},
        Phrase{Errc::core_load, "the core did not load"},
        Phrase{Errc::fpga_not_ready, "the FPGA is not ready"},
        Phrase{Errc::manifest_missing, "its .json file is missing"},
        Phrase{Errc::manifest_unusable, "its .json file is not usable"},
        Phrase{Errc::manifest_mismatch, "it does not match its .json"},
        Phrase{Errc::manifest_unknown_map, "it needs a newer MiSTer"},
        Phrase{Errc::base_mismatch, "its base image does not match"},
        Phrase{Errc::link_blocks_removed, "it cannot read its disks"},
        Phrase{Errc::link_osd_removed, "it cannot show the menu"},
        Phrase{Errc::link_events_removed, "it cannot report its status"},
        Phrase{Errc::link_pads_removed, "it cannot read controllers"},
        Phrase{Errc::inherited_run, "it was left running earlier"},
    };
    static_assert(std::ranges::all_of(kPhrases, [](const Phrase& p) {
        return p.text.size() <= kLineCols;
    }));

    [[nodiscard]] static std::string_view name_of_(std::string_view path) noexcept {
        std::string_view name = infra::stem(path);
        name = name.substr(0, std::min(name.find(" ("), name.find(" [")));
        if (name.size() > kDateDigits + 1) {
            const std::size_t mark = name.size() - kDateDigits - 1;
            const bool dated = name[mark] == '_'
                && std::ranges::all_of(name.substr(mark + 1), [](char c) {
                                   return c >= '0' && c <= '9';
                               });
            if (dated)
                name = name.substr(0, mark);
        }
        return name.empty() ? kUnnamed : name;
    }

    static void append_name_(Text& text, std::string_view name, std::size_t room) noexcept {
        if (name.size() <= room) {
            (void)text.append(name);
            return;
        }
        (void)text.append(name.substr(0, room - kCut.size()));
        (void)text.append(kCut);
    }

    static void append_phrase_(Text& text, Errc why) noexcept {
        const auto row = std::ranges::find(kPhrases, why, &Phrase::why);
        if (row != kPhrases.end()) {
            (void)text.append(row->text);
            return;
        }
        (void)text.append("the load failed (error ");
        (void)text.append(infra::DecimalText{errc_code(why)}.view());
        (void)text.append(")");
    }

    std::optional<Text> held_{};
};

}
