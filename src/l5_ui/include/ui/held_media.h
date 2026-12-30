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
struct PageCall;
struct PageView;

class HeldMedia {
    TASTY_SEAT_RESIDENT(Ui);

public:
    void follow(
        infra::OptRef<const cores::HostPolicy> host,
        proto::BindGeneration gen,
        const app::RememberedStem& stem
    ) noexcept;

    void enter(PageCall& at);

    [[nodiscard]] std::string path(proto::IoIndex drive, const PageView& at) const;

    [[nodiscard]] std::string name(proto::IoIndex drive, const PageView& at) const;

private:
    infra::OptRef<const cores::HostPolicy> host_{};
    proto::BindGeneration gen_{};
    app::RememberedStem stem_{};
    std::vector<std::byte> saved_{};
};

}
