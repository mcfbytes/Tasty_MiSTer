// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <type_traits>

#include "infra/opt_ref.h"
#include "svc/config/setting_value.h"

namespace mister::svc {

class SettingEdit {
public:
    enum class Kind : std::uint8_t { Assign, Remove, AddEntry, RemoveEntry, kCount };

    struct EntryIndex {
        std::uint16_t v = 0;

        [[nodiscard]] static constexpr std::optional<EntryIndex> of_row(std::size_t row) noexcept {
            if (row > std::numeric_limits<std::uint16_t>::max())
                return std::nullopt;
            return EntryIndex{static_cast<std::uint16_t>(row)};
        }

        [[nodiscard]] constexpr std::size_t row() const noexcept { return v; }

        template <class Entries>
        [[nodiscard]] constexpr bool within(const Entries& entries) const noexcept {
            return v < std::size(entries);
        }

        template <std::random_access_iterator It>
        [[nodiscard]] constexpr It from(It first) const noexcept {
            return first + static_cast<std::iter_difference_t<It>>(v);
        }

        template <class T>
        [[nodiscard]] constexpr infra::OptRef<const T> in(std::span<const T> rows) const noexcept {
            if (v < rows.size())
                return infra::OptRef<const T>{rows[v]};
            return std::nullopt;
        }

        friend constexpr bool operator==(EntryIndex, EntryIndex) = default;
    };

    constexpr SettingEdit() noexcept = default;

    [[nodiscard]] static constexpr SettingEdit assign(const SettingValue& value) noexcept {
        SettingEdit e;
        e.kind_ = Kind::Assign;
        e.value_ = value;
        return e;
    }

    [[nodiscard]] static constexpr SettingEdit remove() noexcept { return SettingEdit{}; }

    [[nodiscard]] static constexpr SettingEdit add_entry(const SettingValue& entry) noexcept {
        SettingEdit e;
        e.kind_ = Kind::AddEntry;
        e.value_ = entry;
        return e;
    }

    [[nodiscard]] static constexpr SettingEdit remove_entry(EntryIndex at) noexcept {
        SettingEdit e;
        e.kind_ = Kind::RemoveEntry;
        e.entry_ = at;
        return e;
    }

    [[nodiscard]] constexpr Kind kind() const noexcept { return kind_; }

    [[nodiscard]] constexpr std::optional<SettingValue> value() const noexcept {
        if (kind_ != Kind::Assign && kind_ != Kind::AddEntry)
            return std::nullopt;
        return value_;
    }

    [[nodiscard]] constexpr std::optional<EntryIndex> entry() const noexcept {
        if (kind_ != Kind::RemoveEntry)
            return std::nullopt;
        return entry_;
    }

    friend constexpr bool operator==(const SettingEdit&, const SettingEdit&) = default;

private:
    Kind kind_ = Kind::Remove;
    std::uint8_t pad_ = 0;
    EntryIndex entry_{};
    SettingValue value_{};
};

static_assert(std::is_trivially_copyable_v<SettingEdit>);
static_assert(std::has_unique_object_representations_v<SettingEdit>);
static_assert(sizeof(SettingEdit) == 1040 && alignof(SettingEdit) == 4);

}
