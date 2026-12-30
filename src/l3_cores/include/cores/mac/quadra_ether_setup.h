// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "cores/nic_choice.h"
#include "cores/nic_setup.h"
#include "proto/bit_field.h"
#include "proto/status_bit.h"

namespace mister::cores::mac {

class QuadraEtherSetup final : public INicSetup {
public:
    static constexpr proto::BitField kInterface{proto::StatusBit{7}, 2};
    static constexpr proto::StatusBit kEthernet{6};

    constexpr QuadraEtherSetup() = default;

    [[nodiscard]] NicChoice choice(const proto::StatusWord& status) const noexcept override;

    [[nodiscard]] NicSetupVerdict compose(
        const NicChoice& choice,
        const svc::Vfs& vfs,
        std::string_view home,
        svc::NicCardSetup& out
    ) const override;
};

extern const QuadraEtherSetup kQuadraEtherSetup;

}
