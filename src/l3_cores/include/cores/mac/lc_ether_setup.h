// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "cores/nic_choice.h"
#include "cores/nic_setup.h"
#include "proto/bit_field.h"
#include "proto/status_bit.h"

namespace mister::cores::mac {

class LcEtherSetup final : public INicSetup {
public:
    static constexpr proto::BitField kInterface{proto::StatusBit{36}, 2};
    static constexpr proto::BitField kSuffix{proto::StatusBit{32}, 4};
    static constexpr proto::StatusBit kEthernet{19};

    constexpr LcEtherSetup() = default;

    [[nodiscard]] NicChoice choice(const proto::StatusWord& status) const noexcept override;
    [[nodiscard]] NicSetupVerdict compose(
        const NicChoice& choice,
        const svc::Vfs& vfs,
        std::string_view home,
        svc::NicCardSetup& out
    ) const override;
};

extern const LcEtherSetup kLcEtherSetup;

}
