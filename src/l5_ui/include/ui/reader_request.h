// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "infra/ascii.h"
#include "infra/path_parts.h"
#include "infra/seat.h"
#include "proto/types.h"

namespace mister::ui {

class ReaderRequest {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::string_view kPdfNote = "# This document is a PDF\n"
                                                 "\n"
                                                 "The reader here shows text and Markdown files.\n"
                                                 "\n"
                                                 "Open this PDF on a computer.\n";

    [[nodiscard]] static ReaderRequest built_in(std::string_view text, std::string title) noexcept {
        ReaderRequest r;
        r.title_ = std::move(title);
        r.built_in_ = text;
        return r;
    }

    [[nodiscard]] static ReaderRequest pick(std::string_view rel) {
        std::string title{infra::basename(rel)};
        if (is_pdf(rel))
            return built_in(kPdfNote, std::move(title));
        ReaderRequest r;
        r.rel_ = std::string{rel};
        r.title_ = std::move(title);
        return r;
    }

    [[nodiscard]] static bool is_pdf(std::string_view rel) noexcept {
        return infra::iends_with(rel, ".pdf");
    }

    [[nodiscard]] ReaderRequest at(
        proto::FileOffset from,
        std::vector<proto::FileOffset> back
    ) const {
        ReaderRequest r = *this;
        r.from_ = from;
        r.back_ = std::move(back);
        return r;
    }

    [[nodiscard]] std::string_view rel() const noexcept { return rel_; }

    [[nodiscard]] std::string_view title() const noexcept { return title_; }

    [[nodiscard]] std::string_view built_in_text() const noexcept { return built_in_; }

    [[nodiscard]] bool is_built_in() const noexcept { return rel_.empty(); }

    [[nodiscard]] proto::FileOffset from() const noexcept { return from_; }

    [[nodiscard]] std::span<const proto::FileOffset> back() const noexcept { return back_; }

private:
    ReaderRequest() = default;
    std::string rel_;
    std::string title_;
    std::string_view built_in_;
    proto::FileOffset from_{};
    std::vector<proto::FileOffset> back_{};
};

}
