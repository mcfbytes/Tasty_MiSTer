// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "proto/bit_field.h"
#include "proto/types.h"
#include "ui/page_id.h"
#include "ui/transition.h"

namespace mister::ui {

class OptionItem;

enum class CorePage : std::uint8_t { SubPage, Dips, Cheats, kCount };

class IOptionHost {
public:
    virtual ~IOptionHost() = default;

    virtual void refuse() = 0;

    [[nodiscard]] virtual proto::FieldValue field(proto::BitField bits) const = 0;

    virtual void write_status(proto::BitField bits, proto::FieldValue value) = 0;

    virtual void toggle(proto::BitField bits, bool ex) = 0;

    virtual Transition open_browser(const OptionItem& row) = 0;

    [[nodiscard]] virtual PageId core_page(CorePage which) const = 0;

    virtual Transition open_manual(std::string_view rel) {
        (void)rel;
        refuse();
        return Transition{};
    }

protected:
    IOptionHost() = default;
    IOptionHost(const IOptionHost&) = default;
    IOptionHost& operator=(const IOptionHost&) = default;
};

}
