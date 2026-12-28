// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "app/remembered_path.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/types.h"

namespace mister::cores {
struct HostPolicy;
}

namespace mister::ui {

class CorePort;
class SlotStarts;
struct PageContext;

class HeldMedia {
    TASTY_SEAT_RESIDENT(Ui);

public:
    void follow(
        infra::OptRef<const cores::HostPolicy> host,
        proto::BindGeneration gen,
        const app::RememberedStem& stem
    ) noexcept;

    void enter(PageContext& ctx);

    [[nodiscard]] std::string path(proto::IoIndex drive) const;

    [[nodiscard]] std::string name(proto::IoIndex drive) const;

private:
    infra::OptRef<const cores::HostPolicy> host_{};
    proto::BindGeneration gen_{};
    app::RememberedStem stem_{};
    infra::OptRef<const CorePort> core_{};
    infra::OptRef<const SlotStarts> starts_{};
    std::vector<std::byte> saved_{};
};

}
