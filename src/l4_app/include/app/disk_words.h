// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/lw_word.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/seat_owner_rt.h"
#include "proto/disk_protocol.h"
#include "proto/word_role.h"

namespace mister::app {

using RtWord = LwWord<infra::seat_owner::RT>;

struct DiskWords {
    TASTY_SEAT_MEDIATOR(Main, RT);
    std::optional<RtWord> request{};
    std::optional<RtWord> fifo{};
    std::optional<RtWord> standing{};

    [[nodiscard]] infra::OptRef<RtWord> held(proto::WordUse use) noexcept {
        std::optional<RtWord>* at = nullptr;
        switch (use) {
            case proto::WordUse::DiskRequest:
                at = &request;
                break;
            case proto::WordUse::DiskFifo:
                at = &fifo;
                break;
            case proto::WordUse::DiskStanding:
                at = &standing;
                break;
            case proto::WordUse::StageDoorbell:
            case proto::WordUse::StageDone:
            case proto::WordUse::StageBase:
            case proto::WordUse::StageSize:
                return {};
        }
        if (at == nullptr || !at->has_value())
            return {};
        return infra::OptRef<RtWord>{**at};
    }
};

using DiskWordSet = infra::
    IndexedArray<DiskWords, proto::DiskProtocol::kCount, proto::DiskProtocol>;

}
