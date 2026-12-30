// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "cores/nic_choice.h"
#include "hal/fabric_region.h"
#include "infra/opt_ref.h"
#include "proto/status_word.h"
#include "svc/nic_card_setup.h"

namespace mister::svc {
class Vfs;
}

namespace mister::cores {

enum class NicSetupVerdict : std::uint8_t { Ready, NoRom, BadRom, NoCard };

class INicSetup {
public:
    [[nodiscard]] virtual NicChoice choice(const proto::StatusWord& status) const noexcept = 0;

    [[nodiscard]] virtual NicSetupVerdict compose(
        const NicChoice& choice,
        const svc::Vfs& vfs,
        std::string_view home,
        svc::NicCardSetup& out
    ) const = 0;

    [[nodiscard]] virtual infra::OptRef<const hal::FabricRegion> window() const noexcept {
        return {};
    }

    [[nodiscard]] virtual bool applies_on_reset() const noexcept { return true; }

protected:
    ~INicSetup() = default;
    constexpr INicSetup() = default;
    INicSetup(const INicSetup&) = default;
    INicSetup& operator=(const INicSetup&) = default;
};

}
