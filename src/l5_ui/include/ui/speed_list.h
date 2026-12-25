// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <cstddef>
#include <string_view>

#include "app/baud_menu.h"
#include "cores/types.h"
#include "infra/affine.h"
#include "infra/indexed_span.h"
#include "infra/opt_ref.h"
#include "ui/types.h"

namespace mister::ui {

class SpeedList {
public:
    struct Count {
        std::size_t v = 0;
        using affine_count = Count;
        friend constexpr auto operator<=>(Count, Count) = default;
    };

    struct Pick {
        std::size_t v = 0;
        using affine_count = Count;
        using affine_index = Pick;

        [[nodiscard]] constexpr Pick stepped(CycleDir dir, Count n) const noexcept {
            return Pick{dir == CycleDir::Next ? (v + 1) % n.v : (v + n.v - 1) % n.v};
        }

        [[nodiscard]] constexpr RowIndex row() const noexcept { return RowIndex::truncating(v); }

        [[nodiscard]] static constexpr Pick at_row(RowIndex r) noexcept {
            return Pick{r.before().size()};
        }

        friend constexpr auto operator<=>(Pick, Pick) = default;
    };

    constexpr SpeedList() noexcept = default;

    explicit constexpr SpeedList(const app::BaudMenu& menu) noexcept : v_(menu.offered()) {}

    explicit SpeedList(const app::BaudMenu&&) = delete;

    [[nodiscard]] constexpr bool empty() const noexcept { return v_.empty(); }

    [[nodiscard]] constexpr RowCount row_count() const noexcept {
        return RowCount::truncating(v_.size().v);
    }

    [[nodiscard]] constexpr Pick place_of(cores::BaudRate want) const noexcept {
        const Pick end = infra::affine::end_of<Pick>(v_.size());
        for (Pick p{}; p < end; p += Count{1}) {
            if (v_[p].speed == want)
                return p;
        }
        return Pick{};
    }

    [[nodiscard]] constexpr cores::BaudRate at(Pick place) const noexcept {
        const infra::OptRef<const app::BaudMenu::Choice> c = v_.find(place);
        return c ? c->speed : cores::BaudRate{};
    }

    [[nodiscard]] constexpr std::string_view label_at(Pick place) const noexcept {
        const infra::OptRef<const app::BaudMenu::Choice> c = v_.find(place);
        return c ? c->label.view() : std::string_view{};
    }

    [[nodiscard]] constexpr Pick step(Pick place, CycleDir dir) const noexcept {
        return place.stepped(dir, v_.size());
    }

private:
    infra::IndexedSpan<const app::BaudMenu::Choice, Pick> v_{};
};

}
